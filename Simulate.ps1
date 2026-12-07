param([switch]$Render)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    cmake -S tools/simulator -B tools/simulator/build
    if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }
    cmake --build tools/simulator/build --config Release
    if ($LASTEXITCODE -ne 0) { throw 'Simulator build failed.' }
    if ($Render) {
        & './tools/simulator/build/Release/water_sim.exe' docs/images
        if ($LASTEXITCODE -ne 0) { throw 'Recording failed.' }
        if (Get-Command magick -ErrorAction SilentlyContinue) {
            magick docs/images/demo.gif -layers Optimize docs/images/demo-optimized.gif
            if ($LASTEXITCODE -ne 0) { throw 'GIF optimization failed.' }
            Move-Item -Force -LiteralPath docs/images/demo-optimized.gif -Destination docs/images/demo.gif
            Get-ChildItem docs/images/*.png | ForEach-Object {
                magick $_.FullName -define png:compression-level=9 $_.FullName
                if ($LASTEXITCODE -ne 0) { throw 'PNG optimization failed.' }
            }
        }
    } else {
        & './tools/simulator/build/Release/water_sim.exe' --interactive
        if ($LASTEXITCODE -ne 0) { throw 'Simulator failed.' }
    }
} finally {
    Pop-Location
}
