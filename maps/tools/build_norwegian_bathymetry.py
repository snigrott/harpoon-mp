#!/usr/bin/env python3
"""Build compact vector isobaths from a regional GEBCO 2026 elevation GeoTIFF."""
import argparse, json, shutil, subprocess, tempfile
from pathlib import Path
LEVELS=[-10,-50,-200,-500,-1000,-3000]
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--elevation",required=True,type=Path,help="GEBCO elevation GeoTIFF subset for 0E..10E, 58N..65N")
    p.add_argument("--output",type=Path,default=Path("maps/regional/gebco_2026_norwegian_sea_isobaths.geojson"))
    p.add_argument("--gdal-contour",default="gdal_contour")
    p.add_argument("--ogr2ogr",default="ogr2ogr")
    p.add_argument("--simplify-degrees",type=float,default=0.002)
    a=p.parse_args()
    contour,ogr=shutil.which(a.gdal_contour),shutil.which(a.ogr2ogr)
    if not contour or not ogr: p.error("GDAL tools missing; on Debian install with: apt install gdal-bin")
    if not a.elevation.is_file(): p.error(f"input file does not exist: {a.elevation}")
    if a.simplify_degrees<=0: p.error("--simplify-degrees must be positive")
    a.output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="harpoon-isobaths-") as td:
        raw=Path(td)/"raw.geojson"; simple=Path(td)/"simple.geojson"
        cmd=[contour,"-q","-f","GeoJSON","-a","elev_m","-fl",*map(str,LEVELS),"-b","1",str(a.elevation),str(raw)]
        print("Running:"," ".join(cmd)); subprocess.run(cmd,check=True)
        cmd=[ogr,"-f","GeoJSON","-simplify",str(a.simplify_degrees),str(simple),str(raw)]
        print("Running:"," ".join(cmd)); subprocess.run(cmd,check=True)
        data=json.loads(simple.read_text(encoding="utf-8"))
    for feature in data.get("features",[]):
        props=feature.setdefault("properties",{})
        props["depth_m"]=abs(float(props.pop("elev_m")))
    a.output.write_text(json.dumps(data,separators=(",",":"))+"\n",encoding="utf-8")
    print(f"Wrote {a.output} ({len(data.get('features',[]))} contour features)")
    return 0
if __name__=="__main__": raise SystemExit(main())
