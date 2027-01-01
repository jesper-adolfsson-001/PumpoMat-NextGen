"""Write a fresh OpenFOAM case from Water.FCMacro's SI surface."""
from pathlib import Path
import sys, shutil
base=Path(__file__).resolve().parent
case=Path(sys.argv[1]).resolve()
case.mkdir(parents=True,exist_ok=True)
h=float(sys.argv[2]) if len(sys.argv)>2 else 1.4
shutil.copyfile(base/'water.stl',case/'water.stl')
def put(name,body,kind='dictionary'):
    p=case/name
    p.parent.mkdir(exist_ok=True)
    p.write_text('FoamFile\n{\n version 2.0; format ascii; class '+kind+'; object '+p.name+';\n}\n'+body+'\n')
put('system/meshDict',f'''surfaceFile "water.fms";
maxCellSize {h/1000};
boundaryCellSize {h/1000};
boundaryLayers {{ nLayers 2; thicknessRatio 1.2; }}
renameBoundary {{
 newPatchNames {{
 inlet {{ newName inlet; type patch; }}
 outlet {{ newName outlet; type patch; }}
 walls {{ newName walls; type wall; }}
 }}
}}''')
put('system/controlDict','''application simpleFoam;
startFrom latestTime;
startTime 0;
stopAt endTime;
endTime 350;
deltaT 1;
writeControl timeStep;
writeInterval 50;
purgeWrite 2;
writeFormat ascii;
writePrecision 10;
writeCompression off;
timeFormat general;
timePrecision 6;
runTimeModifiable false;''')
put('system/fvSchemes','''ddtSchemes { default steadyState; }
gradSchemes { default cellLimited Gauss linear 1; }
divSchemes {
 default none;
 div(phi,U) bounded Gauss linearUpwind grad(U);
 div(phi,k) bounded Gauss upwind;
 div(phi,omega) bounded Gauss upwind;
 div((nuEff*dev2(T(grad(U))))) Gauss linear;
}
laplacianSchemes { default Gauss linear limited 0.6; }
interpolationSchemes { default linear; }
snGradSchemes { default limited 0.6; }
wallDist { method meshWave; }''')
put('system/fvSolution','''solvers {
 p { solver GAMG; tolerance 1e-8; relTol 0.05; smoother GaussSeidel; }
 "(U|k|omega)" { solver smoothSolver; smoother symGaussSeidel; tolerance 1e-8; relTol 0.1; }
}
SIMPLE { nNonOrthogonalCorrectors 0; consistent no; }
relaxationFactors { fields { p 0.25; } equations { U 0.65; k 0.6; omega 0.6; } }''')
put('system/decomposeParDict','numberOfSubdomains 4; method scotch;')
for name in ['transportProperties','physicalProperties']:
    put('constant/'+name,'transportModel Newtonian;\nviscosityModel constant;\nnu [0 2 -1 0 0 0 0] 1.004e-6;')
for name in ['turbulenceProperties','momentumTransport']:
    put('constant/'+name,'simulationType RAS;\nRAS { RASModel kOmegaSST; model kOmegaSST; turbulence on; printCoeffs on; }')
def field(name,dim,val,bc,wall,out='zeroGradient'):
    put('0/'+name,f'''dimensions [0 {dim} 0 0 0 0];
internalField uniform {val};
boundaryField {{
 inlet {{ type {bc}; }}
 outlet {{ type {out}; }}
 walls {{ type {wall}; }}
}}''','volVectorField' if name=='U' else 'volScalarField')
field('U','1 -1','(2 0 0)','flowRateInletVelocity; volumetricFlowRate constant 0.000833333333333; value uniform (2.55 0 0)','noSlip')
field('p','2 -2','0','zeroGradient','zeroGradient','fixedValue; value uniform 0')
field('nut','2 -1','0','calculated; value uniform 0','nutkWallFunction; value uniform 0','calculated; value uniform 0')
field('k','2 -2','0.0244','fixedValue; value uniform 0.0244','kqRWallFunction; value uniform 0.0244')
field('omega','0 -1','200','fixedValue; value uniform 200','omegaWallFunction; value uniform 200')
(case/'H.foam').touch()
