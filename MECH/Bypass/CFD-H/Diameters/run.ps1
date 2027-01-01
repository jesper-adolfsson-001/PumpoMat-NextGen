# PowerShell 7, FreeCAD, Python with NumPy and Pillow, and CfdOF v2512.
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../tmp/CFD-H'))
$src = (Resolve-Path "$PSScriptRoot/..").Path
if (!(Test-Path "$root/base/system/meshDict")) {throw 'Expected the original H coarse case under MECH/tmp/CFD-H/base'}
14..18 | ForEach-Object -Parallel {
    $macro=Join-Path $using:src 'Diameters/geometry.py'
    & 'C:/Program Files/FreeCAD 26.3/bin/python.exe' -c "import FreeCAD,runpy,sys; f=sys.argv.pop(1); runpy.run_path(f)" $macro $_
    if ($LASTEXITCODE) {throw "Geometry generation failed at $_ mm"}
} -ThrottleLimit 5
docker run --rm --name pumpo-h-diameters --network none --user 1000:1000 -e OMP_NUM_THREADS=1 -e OPENBLAS_NUM_THREADS=1 -v "${root}/base:/base:ro" -v "${root}/diameters:/out" -v "${src}:/scripts:ro" --entrypoint /bin/bash mmcker/cfdof-openfoam@sha256:0213e103e9cd5656f834b6f2d03529d2b9728cf1f73a1f793cea56822da2e9ad -c 'source /etc/bashrc; python3 -B /scripts/Diameters/solve.py'
if ($LASTEXITCODE) {throw 'Check the logs in MECH/tmp/CFD-H/diameters'}
python -B "$PSScriptRoot/analyse.py"
if ($LASTEXITCODE) {throw 'Analysis failed'}
