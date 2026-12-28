<#
.SYNOPSIS
    Fetches the pinned third-party sources into third_party, or checks the copies that are there.

.DESCRIPTION
      Dear ImGui  v1.91.9b                         MIT
      d3d8to9     255338f (Direct3D 8 interfaces)  BSD-2-Clause

    Each file is taken from GitHub as it is in the commit named below, and has to have the SHA-256
    written down for it. If one has not, or cannot be fetched, nothing in third_party is changed.
    Nothing else in the project is touched, and git is not needed.

    The d3d8to9 commit is the one DxWrapper v1.9.8700.25 (shipped with FLHDE) builds against.
    Only its two interface headers are used; none of its code is compiled into TradeView.

    SQLite is not fetched here: see third_party\sqlite\README.txt.

.PARAMETER Check
    Fetches nothing: compares the copies in third_party with the same hashes. Line endings do not
    count there, because git may have changed them on their way.

.EXAMPLE
    .\scripts\fetch-third-party.ps1
    .\scripts\fetch-third-party.ps1 -Check
#>
[CmdletBinding()]
param([switch]$Check)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'  # the bar makes a download in Windows PowerShell many times slower
$third = Join-Path (Split-Path -Parent $PSScriptRoot) 'third_party'

# A tag can be moved to another commit, a commit's name cannot: v1.91.9b was f5befd2 on 2026-12-27.
# The hashes are of the files as they are in the project they come from, taken on that day; each file was also
# compared with git's own name for its contents, as GitHub lists them for the commit.
$sources = @(
    @{
        Name  = 'Dear ImGui v1.91.9b'
        From  = 'https://raw.githubusercontent.com/ocornut/imgui/f5befd2d29e66809cd1110a152e375a7f1981f06/'
        To    = 'imgui'
        Files = [ordered]@{
            'LICENSE.txt'                   = 'c80c5789748d955c4a650562baa0d750494e2c7128c2ca66aaebe2e3c4e198bf'
            'imconfig.h'                    = '0884061cc43e27e1d346fe18dcd1425792eb2532d3d16610a82eb5ac751f7594'
            'imgui.cpp'                     = 'af1cc31255fbf58d57ecc9d727cbd39a84e44fa8f11be7fd419fa0100c5255d8'
            'imgui.h'                       = '2d0180859ff85e7fe66ed9999b0f05f2fc45176773046a8f86b3b6bd190b0765'
            'imgui_draw.cpp'                = '9d2d9ee6745d9b98d7f39a16da8ffcf783f90bb8c9e931038fc8e9a15cbe3d84'
            'imgui_internal.h'              = '1363c617a743957f367afe1c6c88345870b7aa25ee339809fb915466e4fb9575'
            'imgui_tables.cpp'              = '4ea380fa9d49cac6cbfbc8b969969f9b0705518ec9ca340681d8c70e3eefbc28'
            'imgui_widgets.cpp'             = '54ac29dbcbe70091f5e5fc2cb4099e6d0b9d1c939e5158f2be983cb508714414'
            'imstb_rectpack.h'              = '2efa3d5f7d003c19743b15155dad9f46d9f9fc783a18893d703b431d3c990972'
            'imstb_textedit.h'              = '77010e494caf72c178b573569612aec409d24380409676325a31d02de0ec64b7'
            'imstb_truetype.h'              = '87f08919ae8e7223451d0e9d06b62829075d3e920c9e6ad436db9d7e7427ffce'
            'backends/imgui_impl_win32.cpp' = 'e572de10045298bbf833aa7a15e28d2777df57603b4e50b9c8aa4c878f1e4cfa'
            'backends/imgui_impl_win32.h'   = '606df46db972371ac6b5f5ad94bba75a09657da47b259105c4845c1f8638fa0c'
        }
    }
    @{
        Name  = 'd3d8to9 255338f (interface headers only)'
        From  = 'https://raw.githubusercontent.com/crosire/d3d8to9/255338f698c8270b537f0a91a13f795f4f988250/'
        To    = 'd3d8'
        Flat  = $true  # source/d3d8.hpp there is d3d8/d3d8.hpp here
        Files = [ordered]@{
            'LICENSE.md'           = 'fa65d158beefa55f270ee0c69c42cf5e92cc607d14336e7d74b8524b59a08902'
            'source/d3d8.hpp'      = '1609e8db979ba74a9f56e5bd98b1c147e4732456dd3111f725d6092fbefd5bca'
            'source/d3d8types.hpp' = 'e8e719ab1d03fd907e46c00f534c8a3e2136208f969ae0760bb423f6039bf928'
        }
    }
)

function Get-Sha256([byte[]]$Bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($Bytes)).Replace('-', '').ToLower() } finally { $sha.Dispose() }
}
function Get-Place($Source, [string]$File) {
    if ($Source.Flat) { $File = Split-Path -Leaf $File }
    return Join-Path (Join-Path $third $Source.To) $File.Replace('/', '\')
}

if ($Check) {
    $latin1 = [Text.Encoding]::GetEncoding(28591)  # one character for each byte
    $wrong = foreach ($source in $sources) {
        foreach ($file in $source.Files.Keys) {
            $path = Get-Place $source $file
            if (-not (Test-Path -LiteralPath $path)) { "  missing: $path"; continue }
            $text = $latin1.GetString([IO.File]::ReadAllBytes($path)).Replace("`r`n", "`n")
            if ((Get-Sha256 $latin1.GetBytes($text)) -ne $source.Files[$file]) { "  not the file of $($source.Name): $path" }
        }
        Write-Host "$($source.Name): $($source.Files.Count) files looked at"
    }
    if ($wrong) { throw "third_party is not as it should be:`n$($wrong -join "`n")" }
    Write-Host 'All of them are what was published, line endings apart.'
    exit 0
}

# Windows PowerShell does not offer this by itself on every Windows, and GitHub takes nothing older.
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$temp = Join-Path ([IO.Path]::GetTempPath()) ('tv-fetch-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $temp | Out-Null
try {
    # All of them first, so that a line that breaks does not leave half of one version and half of another.
    $fetched = [ordered]@{}
    foreach ($source in $sources) {
        Write-Host $source.Name
        foreach ($file in $source.Files.Keys) {
            $at = Join-Path $temp "$($fetched.Count)"
            Invoke-WebRequest -Uri ($source.From + $file) -OutFile $at -UseBasicParsing
            $hash = Get-Sha256 ([IO.File]::ReadAllBytes($at))
            if ($hash -ne $source.Files[$file]) { throw "$($source.From)$file is not what it was: its SHA-256 is $hash. Nothing was changed." }
            $fetched[(Get-Place $source $file)] = $at
        }
    }
    foreach ($path in $fetched.Keys) {
        New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
        Copy-Item -LiteralPath $fetched[$path] -Destination $path -Force
    }
    Write-Host "Done: $($fetched.Count) files in $third, each with the hash it should have."
} finally {
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
