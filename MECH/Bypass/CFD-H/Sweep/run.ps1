# Run from PowerShell with Docker Desktop, Python 3 and NumPy.
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../tmp/CFD-H'))
if (!(Test-Path "$root/base/350/phi")) {throw "The original 104,902-cell base case at iteration 350 is required. Rebuild with ../run.ps1 -Coarse and use that case as base."}
New-Item -ItemType Directory -Force "$root/sweep" | Out-Null
docker run --rm --name pumpo-h-sweep --network none --user 1000:1000 -e OMP_NUM_THREADS=1 -e OPENBLAS_NUM_THREADS=1 -v "${root}/base:/base:ro" -v "${root}/sweep:/out" -v "${PSScriptRoot}:/scripts:ro" --entrypoint /bin/bash mmcker/cfdof-openfoam@sha256:0213e103e9cd5656f834b6f2d03529d2b9728cf1f73a1f793cea56822da2e9ad -c 'source /etc/bashrc; python3 -B /scripts/solve.py'
if ($LASTEXITCODE) {throw "OpenFOAM stopped. Inspect the logs in $root/sweep."}
docker run --rm --name pumpo-h-ref -e EXTEND=1 --network none --user 1000:1000 -e OMP_NUM_THREADS=1 -e OPENBLAS_NUM_THREADS=1 -v "${root}/base:/base:ro" -v "${root}/sweep:/out" -v "${PSScriptRoot}:/scripts:ro" --entrypoint /bin/bash mmcker/cfdof-openfoam@sha256:0213e103e9cd5656f834b6f2d03529d2b9728cf1f73a1f793cea56822da2e9ad -c 'source /etc/bashrc; python3 -B /scripts/solve.py'
if ($LASTEXITCODE) {throw "Reference continuation failed"}
python -B "$PSScriptRoot/analyse.py"
if ($LASTEXITCODE) {throw "Sweep analysis failed."}
python -B "$PSScriptRoot/slices.py"
if ($LASTEXITCODE) {throw "Section rendering failed"}
python -B "$PSScriptRoot/report.py"
if ($LASTEXITCODE) {throw "Report generation failed."}
