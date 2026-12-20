#!/usr/bin/env python3
"""Export rich synthetic records as gzip files and exact ground truth."""
import argparse,csv,gzip,hashlib,subprocess
from pathlib import Path

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--generator',type=Path,default=Path('./bin/loggen'));p.add_argument('--output',type=Path,default=Path('corpus'));p.add_argument('--servers',type=int,default=10);p.add_argument('--records',type=int,default=50000);p.add_argument('--seed',type=int,default=123);a=p.parse_args()
    if not 1<=a.servers<=10 or not 1<=a.records<=10000000 or not 0<=a.seed<=2147483647:p.error('argument out of range')
    a.output.mkdir(parents=True,exist_ok=True);rows=[]
    for i in range(1,a.servers+1):
        dest=a.output/f'srv-{i:02d}.log.gz';count=err=warn=login=0;sha=hashlib.sha256()
        with subprocess.Popen([str(a.generator.resolve()),'--stdout',str(i),str(a.records),str(a.seed)],stdout=subprocess.PIPE) as proc:
            with dest.open('wb') as raw,gzip.GzipFile(filename='',fileobj=raw,mode='wb',mtime=0) as f:
                for line in proc.stdout:
                    ts,srv,service,severity,msg=line.rstrip(b'\n').split(b'|');assert srv==f'srv-{i:02d}'.encode();count+=1;err+=severity==b'ERROR';warn+=severity==b'WARN';login+=severity==b'WARN' and service==b'auth' and msg==b'Login failed';sha.update(line);f.write(line)
            if proc.wait()!=0 or count!=a.records:raise RuntimeError(f'generator failed for server {i}')
        rows.append([dest.name,count,err,warn,count-err-warn,login,a.seed,sha.hexdigest()]);print(f'{dest}: {count} records',flush=True)
    with (a.output/'manifest.csv').open('w',newline='') as f:
        writer=csv.writer(f);writer.writerow(['file','records','errors','warns','info','login_matches','seed','sha256_uncompressed']);writer.writerows(rows)
if __name__=='__main__':main()
