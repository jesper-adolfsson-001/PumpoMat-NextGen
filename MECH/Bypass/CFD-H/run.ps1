# From the project root, run with PowerShell 7 and Docker Desktop (Linux containers).
param([switch]$Coarse)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$case = [IO.Path]::GetFullPath((Join-Path $here "../../tmp/CFD-H/run-$stamp"))
$size = if ($Coarse) {1.4} else {1.05}
if (Test-Path $case) {throw "Case directory already exists"}
if (!(Test-Path "$here/water.stl")) {
    & 'C:/Program Files/FreeCAD 26.3/bin/python.exe' -c "import FreeCAD,runpy,sys; runpy.run_path(sys.argv[1])" "$here/Water.FCMacro"
    if ($LASTEXITCODE) {throw "FreeCAD surface export failed"}
}
python "$here/case.py" $case $size
if ($LASTEXITCODE) {throw "Case setup failed"}
$run = @'
source /etc/bashrc
set -e
cd /work
export OMP_NUM_THREADS=4
surfaceFeatureEdges -angle 40 water.stl water.fms > surface.log
cartesianMesh > mesh.log
checkMesh > check.log
grep "Mesh OK" check.log
if [ "$MODE" = "base" ]; then
    simpleFoam > solve.log
else
    decomposePar > decomp.log
    mpirun -np 4 simpleFoam -parallel > solve.log
    reconstructPar -latestTime > reconstruct.log
    sed -i "s/endTime 350;/endTime 600;/" system/controlDict
    sed -i "s/relTol 0.05;/relTol 0.002;/" system/fvSolution
    mpirun -np 4 simpleFoam -parallel > refine.log
    reconstructPar -time 550,600 > final.log
fi
'@
$mode = if ($Coarse) {'base'} else {'fine'}
Write-Host "Case output $case"
docker run --rm --network none --user 1000:1000 -e "MODE=$mode" -v "${case}:/work" --entrypoint /bin/bash mmcker/cfdof-openfoam@sha256:0213e103e9cd5656f834b6f2d03529d2b9728cf1f73a1f793cea56822da2e9ad -c ($run.Replace("`r",""))
if ($LASTEXITCODE) {throw "OpenFOAM failed. See logs in $case"}
python -B "$here/measure.py" $case
if ($LASTEXITCODE) {throw "Flux measurement failed"}
python -B "$here/section.py" $case "$case/velocity.png"
if ($LASTEXITCODE) {throw "Section plot failed"}
