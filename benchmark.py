#!/usr/bin/env python3
"""Four required configurations, three trials each; print raw CSV to stdout.
Run from the root after make. The delay of 0 means unpaced input, not a fixed arrival rate.
"""
import argparse,csv,subprocess,re,sys,statistics,os,signal
from pathlib import Path
ROOT=Path(__file__).resolve().parent
p=argparse.ArgumentParser();p.add_argument('--records',type=int,default=20000);p.add_argument('--capacity',type=int,default=256);p.add_argument('--delay-us',type=int,default=0);p.add_argument('--seed',type=int,default=123);a=p.parse_args()
w=csv.writer(sys.stdout);w.writerow(['servers','workers','trial','records_per_server','seed','capacity','delay_us','processed','seconds','throughput','cpu_percent','peak_rss_kb']);med={}
for n in (1,10):
    for workers in (1,4):
        times=[]
        for trial in range(1,4):
            proc=subprocess.Popen(['./bin/collector',str(n),str(workers),str(a.capacity),str(a.records),str(a.delay_us),str(a.seed),'0'],cwd=ROOT,text=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE,start_new_session=True)
            try:out,err=proc.communicate(timeout=180)
            except subprocess.TimeoutExpired:os.killpg(proc.pid,signal.SIGKILL);proc.communicate();raise
            if proc.returncode:raise SystemExit(err or f'exit {proc.returncode}')
            summary=next(line for line in out.splitlines() if line.startswith('SUMMARY '));d=dict(re.findall(r'(\w+)=([\d.]+)',summary));sec=float(d['seconds']);cpu=float(d['cpu_seconds']);processed=int(d['processed']);assert processed==n*a.records and int(d['accepted'])==processed and int(d['failed'])==0 and sec>0
            times.append(sec);w.writerow([n,workers,trial,a.records,a.seed,a.capacity,a.delay_us,processed,sec,processed/sec,100*cpu/sec,d['rss_kb']]);sys.stdout.flush()
        med[n,workers]=statistics.median(times)
    print(f'{n} server(s): speedup S4={med[n,1]/med[n,4]:.3f} (median times)',file=sys.stderr)
