"""Writes the icon fixtures: small TGA pictures, Freelancer "UTF" files (.3db) around them, and the
icons of the hand-made mini install. Run from anywhere; the files are checked in, so this is only
needed to change them.

The layouts follow what Freelancer: HD Edition's own icon files look like (read with a separate
script): a 56-byte header, 44-byte tree entries, a block of names, a block of data; the picture
sits at "Texture library\\<name>\\MIP0" as a whole TGA file.
"""
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
MINI = os.path.join(HERE, '..', 'mini', 'DATA', 'equipment', 'icons')


# ---------------------------------------------------------------------------------------- TGA
def tga(width, height, pixel, kind='rgb24', top_down=False, ident=b'', footer=False):
    """pixel(x, y) -> (r, g, b, a) with y counted from the top. kind: rgb24, rgba32, palette8,
    rle24, rle-palette8, grey8."""
    rows = [[pixel(x, y) for x in range(width)] for y in range(height)]
    if not top_down:
        rows.reverse()
    flat = [p for row in rows for p in row]
    palette = b''
    cmap = (0, 0, 0)
    if 'palette' in kind:
        colours = []
        for p in flat:
            if p[:3] not in colours:
                colours.append(p[:3])
        assert len(colours) <= 256
        palette = b''.join(bytes((c[2], c[1], c[0])) for c in colours)
        cmap = (0, len(colours), 24)
        units = [bytes((colours.index(p[:3]),)) for p in flat]
        bpp, alpha_bits = 8, 0
    elif kind == 'grey8':
        units = [bytes((p[0],)) for p in flat]
        bpp, alpha_bits = 8, 0
    elif kind == 'rgba32':
        units = [bytes((p[2], p[1], p[0], p[3])) for p in flat]
        bpp, alpha_bits = 32, 8
    else:
        units = [bytes((p[2], p[1], p[0])) for p in flat]
        bpp, alpha_bits = 24, 0
    if kind.startswith('rle'):
        body = b''
        i = 0
        while i < len(units):
            run = 1
            while i + run < len(units) and run < 128 and units[i + run] == units[i]:
                run += 1
            if run > 1:
                body += bytes((0x80 | (run - 1),)) + units[i]
                i += run
            else:
                raw = 1
                while i + raw < len(units) and raw < 128 and units[i + raw] != units[i + raw - 1]:
                    raw += 1
                body += bytes((raw - 1,)) + b''.join(units[i:i + raw])
                i += raw
    else:
        body = b''.join(units)
    image_type = {'rgb24': 2, 'rgba32': 2, 'palette8': 1, 'rle24': 10, 'rle-palette8': 9, 'grey8': 3}[kind]
    header = struct.pack('<BBBHHBHHHHBB', len(ident), 1 if palette else 0, image_type, cmap[0], cmap[1], cmap[2], 0, 0,
                         width, height, bpp, alpha_bits | (0x20 if top_down else 0))
    out = header + ident + palette + body
    if footer:
        out += b'\0' * 8 + b'TRUEVISION-XFILE.\0'
    return out


# ---------------------------------------------------------------------------------------- DDS
def c565(rgb):
    """A colour as DXT stores it. The fixtures use colours that survive this exactly."""
    return ((rgb[0] * 31 // 255) << 11) | ((rgb[1] * 63 // 255) << 5) | (rgb[2] * 31 // 255)


def colour_block(c0, c1, picks):
    """Eight bytes: two colours and, for each of the 16 pixels (rows from the top), which of four to use."""
    bits = 0
    for i, pick in enumerate(picks):
        bits |= pick << (2 * i)
    return struct.pack('<HHI', c0, c1, bits)


def dds(width, height, fourcc, body, masks=None, bits=0, mips=1):
    """A DDS file: 'DDS ', the 124-byte header, the pixels. masks = (red, green, blue, alpha) for a plain one."""
    flags = 0x4 if fourcc else (0x40 | (0x1 if masks and masks[3] else 0))
    pixel_format = struct.pack('<II4sIIIII', 32, flags, fourcc or b'\0\0\0\0', bits, *(masks or (0, 0, 0, 0)))
    header = struct.pack('<IIIIIII', 124, 0x1007 | (0x20000 if mips > 1 else 0), height, width, 0, 0, mips) + b'\0' * 44 + pixel_format
    header += struct.pack('<IIIII', 0x1000, 0, 0, 0, 0)
    assert len(header) == 124
    return b'DDS ' + header + body


RED, GREEN, BLUE, WHITE, BLACK = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255), (0, 0, 0)


def dxt1_four_blocks():
    """8 x 8, one block for each thing a DXT1 block can do (see test_icons.cpp)."""
    plain_red = colour_block(c565(RED), c565(BLACK), [0] * 16)
    checker = colour_block(c565(GREEN), c565(BLUE), [(x + y) % 2 for y in range(4) for x in range(4)])
    # White above black as a number: four colours, the two in between a third of the way each.
    shades = colour_block(c565(WHITE), c565(BLACK), [0, 2, 3, 1] * 4)
    # Black first, which is not above white: three colours, and the fourth pick is "nothing here".
    holes = colour_block(c565(BLACK), c565(WHITE), [0, 1, 2, 3] * 4)
    return plain_red + checker + shades + holes


def map_picture():
    """The mini install's universe map: 16 x 16, a colour to each quarter."""
    quarters = {(0, 0): (0, 0, 132), (1, 0): (255, 130, 0), (0, 1): (0, 130, 132), (1, 1): (132, 0, 132)}
    body = b''
    for by in range(4):
        for bx in range(4):
            body += colour_block(c565(quarters[(bx // 2, by // 2)]), 0, [0] * 16)
    return dds(16, 16, b'DXT1', body)


# ---------------------------------------------------------------------------------------- UTF
def utf(tree):
    """tree: list of (name, bytes) for a leaf or (name, list) for a folder, under the root."""
    names = bytearray(b'\\\0')
    entries = []  # [peer, name, flags, child, allocated, size]
    data = bytearray()

    def name_at(text):
        at = len(names)
        names.extend(text.encode('latin-1') + b'\0')
        return at

    def add(items):
        first = None
        previous = None
        for name, content in items:
            me = len(entries)
            entries.append(None)
            if isinstance(content, (bytes, bytearray)):
                at = len(data)
                data.extend(content)
                data.extend(b'\0' * (-len(content) % 4))
                entries[me] = [0, name_at(name), 0x80, at, len(content) + (-len(content) % 4), len(content)]
            else:
                entries[me] = [0, name_at(name), 0x10, 0, 0, 0]
                child = add(content)
                entries[me][3] = child * 44 if child is not None else 0
            if previous is not None:
                entries[previous][0] = me * 44
            else:
                first = me
            previous = me
        return first

    entries.append([0, 0, 0x10, 44, 0, 0])
    add(tree)
    nodes = b''.join(struct.pack('<11I', e[0], e[1], e[2], 0, e[3], e[4], e[5], e[5], 69819476, 69819476, 69819476) for e in entries)
    node_offset = 56
    names_offset = node_offset + len(nodes)
    data_offset = names_offset + len(names)
    header = struct.pack('<4s13I', b'UTF ', 0x101, node_offset, len(nodes), 0, 44, names_offset, len(names), len(names), data_offset, 0, 0, 0, 0)
    return header + nodes + bytes(names) + bytes(data)


def icon_file(texture_name, picture, leaf='MIP0'):
    """Shaped like the game's own icon files: a mesh, a material, then the texture."""
    return utf([
        ('VMeshLibrary', [('data.fixture.lod0-112.vms', [('VMeshData', b'\x01' * 168)])]),
        ('Exporter Version', b'fixture exporter 1.0\0'),
        ('VMeshPart', [('VMeshRef', b'\x02' * 60)]),
        ('Material library', [('Material count', struct.pack('<I', 1)),
                              ('ICON', [('Type', b'DcDt\0'), ('Dt_name', texture_name.encode() + b'\0'), ('Dt_flags', struct.pack('<I', 0))])]),
        ('Texture library', [(texture_name, [(leaf, picture)])]),
    ])


def write(folder, name, content):
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name), 'wb') as out:
        out.write(content)


# The 4 x 3 test picture: every pixel its own colour, so a flipped or shifted read shows.
def small(x, y):
    return (10 + x * 50, 20 + y * 60, 200 - x * 30 - y * 10, 40 + x * 10 + y * 50)


# An icon of the mini install: one colour, with a white square in the top left corner.
def tile(colour, alpha=255):
    return lambda x, y: ((255, 255, 255, alpha) if x < 16 and y < 16 else colour + (alpha,))


def main():
    for name, kind, top_down in [('rgb24-bottomup', 'rgb24', False), ('rgb24-topdown', 'rgb24', True), ('rgba32-topdown', 'rgba32', True),
                                 ('rgba32-bottomup', 'rgba32', False), ('palette8', 'palette8', False), ('rle24', 'rle24', True),
                                 ('rle-palette8', 'rle-palette8', False), ('grey8', 'grey8', False)]:
        write(HERE, name + '.tga', tga(4, 3, small, kind, top_down))
    # Runs of equal pixels, so that the run-length file has both kinds of packet in it.
    write(HERE, 'rle24-runs.tga', tga(8, 2, lambda x, y: (200, 10, 10, 255) if x < 5 else (x * 20, y * 100, 7, 255), 'rle24', True))
    write(HERE, 'with-id-and-footer.tga', tga(4, 3, small, 'rgb24', False, ident=b'hello', footer=True))
    whole = tga(4, 3, small, 'rgb24')
    write(HERE, 'truncated.tga', whole[:len(whole) - 7])
    write(HERE, 'rle-truncated.tga', tga(8, 2, lambda x, y: (200, 10, 10, 255), 'rle24', True)[:-2])
    write(HERE, 'huge.tga', struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, 60000, 60000, 24, 0) + b'\0' * 64)
    write(HERE, 'empty.tga', struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 24, 0))

    picture = tga(4, 3, small, 'rgb24')
    good = icon_file('GOLD.tga', picture)
    write(HERE, 'icon.3db', good)
    write(HERE, 'two-textures.3db', utf([('Texture library', [('first.tga', [('MIP0', picture)]),
                                                              ('second.tga', [('MIP0', tga(2, 2, lambda x, y: (1, 2, 3, 255)))])])]))
    write(HERE, 'dds.3db', icon_file('GOLD.dds', b'DDS ' + b'\0' * 124, leaf='MIPS'))

    # DDS pictures, the other kind a texture library holds (as "MIPS": the picture and its smaller copies).
    dxt1 = dxt1_four_blocks()
    write(HERE, 'dxt1.dds', dds(8, 8, b'DXT1', dxt1))
    # The same with its smaller copies after it, which are not wanted.
    write(HERE, 'dxt1-mips.dds', dds(8, 8, b'DXT1', dxt1 + colour_block(c565(BLUE), 0, [0] * 16) * 2, mips=3))
    # 6 x 5: the blocks reach past the right and bottom edges.
    write(HERE, 'dxt1-odd.dds', dds(6, 5, b'DXT1', dxt1))
    # DXT3: four bits of alpha for each pixel, then a colour block that always has four colours.
    alphas = bytes((2 * i) | ((2 * i + 1) << 4) for i in range(8))
    write(HERE, 'dxt3.dds', dds(4, 4, b'DXT3', alphas + colour_block(c565(BLACK), c565(WHITE), [0, 1, 2, 3] * 4)))
    # DXT5: two alphas and three bits a pixel to pick between them. First above second: eight steps.
    # Otherwise six steps, then "none" and "all".
    def alpha_block(a0, a1, picks):
        bits = 0
        for i, pick in enumerate(picks):
            bits |= pick << (3 * i)
        return bytes([a0, a1]) + bits.to_bytes(6, 'little')
    picks = [0, 1, 2, 3, 4, 5, 6, 7] * 2
    write(HERE, 'dxt5.dds', dds(8, 4, b'DXT5', alpha_block(255, 0, picks) + colour_block(c565(RED), c565(BLACK), [0] * 16) +
                                alpha_block(0, 255, picks) + colour_block(c565(BLUE), c565(BLACK), [0] * 16)))
    # Not packed at all: blue, green, red, alpha, as Direct3D likes it; and three bytes a pixel.
    write(HERE, 'bgra32.dds', dds(4, 3, None, b''.join(bytes([small(x, y)[2], small(x, y)[1], small(x, y)[0], small(x, y)[3]])
                                                        for y in range(3) for x in range(4)),
                                  masks=(0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000), bits=32))
    write(HERE, 'bgr24.dds', dds(4, 3, None, b''.join(bytes([small(x, y)[2], small(x, y)[1], small(x, y)[0]]) for y in range(3) for x in range(4)),
                                 masks=(0x00FF0000, 0x0000FF00, 0x000000FF, 0), bits=24))
    whole = dds(8, 8, b'DXT1', dxt1)
    write(HERE, 'dxt1-truncated.dds', whole[:len(whole) - 5])
    write(HERE, 'huge.dds', dds(60000, 60000, b'DXT1', b'\0' * 64))
    write(HERE, 'empty.dds', dds(0, 0, b'DXT1', b''))
    write(HERE, 'unknown-kind.dds', dds(8, 8, b'ATI2', dxt1))
    write(HERE, 'short-header.dds', whole[:90])
    write(HERE, 'dxt1.3db', icon_file('MAP.dds', dds(8, 8, b'DXT1', dxt1), leaf='MIPS'))
    write(HERE, 'no-texture.3db', utf([('Exporter Version', b'fixture exporter 1.0\0')]))
    write(HERE, 'bad-picture.3db', icon_file('GOLD.tga', b'this is not a picture'))
    write(HERE, 'not-utf.3db', b'[Good]\r\nnickname = not_a_tree\r\n')
    write(HERE, 'truncated.3db', good[:len(good) * 6 // 10])
    write(HERE, 'short-header.3db', good[:30])

    # Broken trees. Entry 1 is the root's first child (VMeshLibrary, a folder).
    def patched(offset_in_nodes, value):
        b = bytearray(good)
        struct.pack_into('<I', b, 56 + offset_in_nodes, value)
        return bytes(b)
    write(HERE, 'peer-loop.3db', patched(44 + 0, 44))            # its next sibling is itself
    write(HERE, 'child-loop.3db', patched(44 + 16, 44))          # its first child is itself
    write(HERE, 'entry-outside.3db', patched(44 + 0, 44 * 4000))  # its next sibling lies outside the tree
    write(HERE, 'name-outside.3db', patched(44 + 4, 100000))      # its name lies outside the names
    leaf = good.rindex(b'MIP0')  # find the MIP0 entry: the one whose name offset points at this text
    names_offset = struct.unpack_from('<I', good, 24)[0]
    for i in range(struct.unpack_from('<I', good, 12)[0] // 44):
        if struct.unpack_from('<I', good, 56 + i * 44 + 4)[0] == leaf - names_offset:
            write(HERE, 'data-outside.3db', patched(i * 44 + 24, 5000000))  # says it is far longer than the file

    # The mini install's own icons (see its goods.ini).
    write(MINI, 'gold.3db', icon_file('gold.tga', tga(64, 64, tile((224, 176, 32)), 'palette8')))
    write(MINI, 'water.3db', icon_file('water.tga', tga(64, 64, tile((32, 96, 224), alpha=0), 'rgba32')))   # alpha 0 all over
    write(MINI, 'engines.3db', icon_file('engines.tga', tga(64, 64, tile((150, 150, 160)), 'rle24', top_down=True)))
    write(MINI, 'fighter.3db', icon_file('fighter.tga', tga(64, 64, tile((40, 200, 80)), 'rle-palette8')))
    write(MINI, 'gun.3db', icon_file('gun.dds', b'DDS ' + b'\0' * 124, leaf='MIPS'))                      # a DDS picture with nothing in it

    # The mini install's universe map, where the game keeps its own.
    write(os.path.join(HERE, '..', 'mini', 'DATA', 'INTERFACE', 'NEURONET', 'NAVMAP', 'NEWNAVMAP'), 'nav_prettymap.3db',
          icon_file('fancymap.tga', map_picture(), leaf='MIPS'))


if __name__ == '__main__':
    main()
