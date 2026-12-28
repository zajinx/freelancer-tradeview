"""Writes the sound fixtures: small WAV files, good and broken, the sound lists that go with them,
and the sounds of the hand-made mini install. Run from anywhere; the files are checked in, so this
is only needed to change them.

There is no MPEG Layer 3 sound here: making one takes an encoder. The game's own are used instead,
in tests/test_fulldata_sound.cpp, when an install is named.
"""
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
LISTS = os.path.join(HERE, 'lists')
MINI = os.path.join(HERE, '..', 'mini', 'DATA', 'audio')

# The samples tests/test_sound.cpp expects.
MONO = [0, 1000, -1000, 32767, -32768, 2, -2, 300]
STEREO = [100, -100, 200, -200, 32767, -32768, 0, 4]
BYTES = [128, 255, 0, 129, 127]  # 8-bit samples are unsigned: 128 is silence


def chunk(name, content, says=None):
    """says: the size to claim, when it is not the real one."""
    return name + struct.pack('<I', len(content) if says is None else says) + content + b'\0' * (len(content) & 1)


def fmt(tag=1, channels=1, rate=22050, bits=16, align=None, extra=b''):
    align = channels * bits // 8 if align is None else align
    return chunk(b'fmt ', struct.pack('<HHIIHH', tag, channels, rate & 0xFFFFFFFF, (rate * align) & 0xFFFFFFFF, align, bits) + extra)


def riff(*chunks):
    body = b'WAVE' + b''.join(chunks)
    return b'RIFF' + struct.pack('<I', len(body)) + body


def pcm16(samples):
    return struct.pack('<%dh' % len(samples), *samples)


def write(folder, name, content):
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name), 'wb') as out:
        out.write(content)


def main():
    mono = chunk(b'data', pcm16(MONO))
    write(HERE, 'pcm16-mono.wav', riff(fmt(), mono))
    write(HERE, 'pcm16-stereo.wav', riff(fmt(channels=2, rate=44100), chunk(b'data', pcm16(STEREO))))
    write(HERE, 'pcm8-mono.wav', riff(fmt(rate=11025, bits=8), chunk(b'data', bytes(BYTES))))
    write(HERE, 'fmt18.wav', riff(fmt(extra=b'\0\0'), mono))  # the format with its (empty) extension field
    write(HERE, 'extra-chunks.wav', riff(chunk(b'LIST', b'INFOISFT\4\0\0\0abc\0'), fmt(), chunk(b'fact', struct.pack('<I', 3)),
                                         chunk(b'cue ', b'\0' * 4), mono, chunk(b'LIST', b'INFO')))
    write(HERE, 'odd-chunk.wav', riff(fmt(), chunk(b'note', b'odd'), mono))  # three bytes, then one that pads
    write(HERE, 'half-a-sample.wav', riff(fmt(channels=2), chunk(b'data', pcm16([7, 8, 9]))))  # its last frame lacks a channel
    # Five seconds at 1,000 samples a second, each second at its own level.
    write(HERE, 'five-seconds.wav', riff(fmt(rate=1000, bits=8), chunk(b'data', b''.join(bytes([138 + 10 * s]) * 1000 for s in range(5)))))

    # Refused, each for its own reason.
    write(HERE, 'data-too-long.wav', riff(fmt(), chunk(b'data', pcm16(MONO), says=4000)))
    write(HERE, 'data-far-too-long.wav', riff(fmt(), chunk(b'data', pcm16(MONO), says=0xFFFFFFFF)))
    write(HERE, 'chunk-too-long.wav', riff(fmt(), chunk(b'note', b'abcd', says=0xFFFFFFF0), mono))
    write(HERE, 'truncated-header.wav', riff(fmt(), mono)[:26])
    write(HERE, 'not-riff.wav', b'[Sound]\r\nnickname = not_a_wave_file\r\n')
    write(HERE, 'not-wave.wav', b'RIFF' + struct.pack('<I', 20) + b'AVI ' + b'\0' * 16)
    write(HERE, 'adpcm.wav', riff(fmt(tag=2, bits=4, align=256, extra=b'\0\0'), chunk(b'data', b'\0' * 256)))
    write(HERE, 'pcm24.wav', riff(fmt(bits=24), chunk(b'data', b'\0' * 24)))
    write(HERE, 'zero-channels.wav', riff(fmt(channels=0), mono))
    write(HERE, 'six-channels.wav', riff(fmt(channels=6), chunk(b'data', b'\0' * 24)))
    write(HERE, 'zero-rate.wav', riff(fmt(rate=0), mono))
    write(HERE, 'huge-rate.wav', riff(fmt(rate=0x7FFFFFFF), mono))
    write(HERE, 'bad-align.wav', riff(fmt(align=0), mono))
    write(HERE, 'short-fmt.wav', riff(chunk(b'fmt ', b'\1\0\1\0'), mono))
    write(HERE, 'no-fmt.wav', riff(mono))
    write(HERE, 'no-data.wav', riff(fmt()))
    write(HERE, 'empty-data.wav', riff(fmt(), chunk(b'data', b'')))
    write(HERE, 'mp3-short-fmt.wav', riff(fmt(tag=0x55, bits=0, align=1), chunk(b'data', b'\0' * 64)))  # lacks its extension

    # What the game's own MP3 files say in their format, around bytes that are not MP3.
    layer3 = struct.pack('<HHIIHH', 0x55, 1, 22050, 4000, 2, 0) + bytes.fromhex('0c00010002000000010001007105')
    write(HERE, 'mp3-not-really.wav', riff(chunk(b'fmt ', layer3), chunk(b'data', b'this is not a sound ' * 40)))

    # An install's sound lists, with something wrong in most of them. "shared" is in two of them.
    write(LISTS, 'freelancer.ini', b"""; For the sound list tests: three lists that can be read, one that is missing, one that is damaged.
[Freelancer]
data path = .

[Data]
sounds = first.ini
sounds = missing.ini ; not there, on purpose
sounds = damaged.ini
equipment = not_a_sound_list.ini
Sounds = second.ini

[Elsewhere]
sounds = not_a_sound_list.ini
""")
    write(LISTS, 'first.ini', b"""[Sound]
nickname = shared
file = first.wav
attenuation = -12

[Sound]
nickname = No_File

[Sound]
file = no_nickname.wav

[Voice]
nickname = not_a_sound
file = voice.wav

[Sound]
nickname = twice
file = once.wav

[Sound]
nickname = TWICE
file = again.wav
attenuation = -9

[Sound]
nickname = Half_Steps ; attenuations are whole numbers in the game, but need not be
file = half_steps.wav
attenuation = -20.5

[Sound]
nickname = in_words
file = in_words.wav
attenuation = very quiet

[Sound]
nickname = not_a_number
file = not_a_number.wav
attenuation = nan
""")
    write(LISTS, 'second.ini', b"""[Sound]
nickname = Shared
file = second.wav
attenuation = -3

[Sound]
nickname = only_in_second
file = deeper\\second.wav
attenuation = 4
""")
    write(LISTS, 'not_a_sound_list.ini', b"""[Sound]
nickname = not_listed
file = not_listed.wav
""")
    write(LISTS, 'damaged.ini', b'BINI\1\0\0\0\xff\xff\xff\x7f')  # the binary form, cut short

    # The mini install's interface sounds: two short square waves.
    write(MINI, 'interface_sounds.ini', b"""; The interface sounds of the mini install, laid out like the game's own list.
[Sound]
nickname = ui_item_select
type = interface
file = audio\\sounds\\ui\\select.wav
attenuation = -8

[Sound]
nickname = UI_Select_Confirm
type = interface
file = audio\\sounds\\ui\\confirm.wav
attenuation = -8

[Sound]
nickname = ui_select_reject ; its file is not there, on purpose
type = interface
file = audio\\sounds\\ui\\reject.wav

; The rest of what the trade window plays (see kCueSounds in the plugin's game_data.cpp).
[Sound]
nickname = ui_open_infocard
type = interface
file = audio\\sounds\\ui\\confirm.wav
attenuation = -8

[Sound]
nickname = ui_close_infocard
type = interface
file = audio\\sounds\\ui\\select.wav
attenuation = -8

[Sound]
nickname = ui_filter_select
type = interface
file = audio\\sounds\\ui\\select.wav
attenuation = -6

[Sound]
nickname = ui_rollover
type = interface
file = audio\\sounds\\ui\\select.wav
attenuation = -25
""")
    ui = os.path.join(MINI, 'sounds', 'ui')
    write(ui, 'select.wav', riff(fmt(), chunk(b'data', pcm16([8000 if i // 10 % 2 == 0 else -8000 for i in range(441)]))))
    write(ui, 'confirm.wav', riff(fmt(), chunk(b'data', pcm16([6000 if i // 15 % 2 == 0 else -6000 for i in range(882)]))))


if __name__ == '__main__':
    main()
