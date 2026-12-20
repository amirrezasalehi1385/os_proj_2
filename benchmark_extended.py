#!/usr/bin/env python3
"""Run from Linux/Docker/WSL. Standard library only. Actual measured trials."""
import argparse,csv,itertools,json,os,platform,random,re,signal,statistics as st,subprocess,time,hashlib
from pathlib import Path

def expected(i,n,seed):
    mask=2**32-1;s=(seed^(i*0x9e3779b9))&mask;s=s or 1;e=w=l=0
    for _ in range(n):
        s^=(s<<13)&mask;s^=s>>17;s^=(s<<5)&mask;k=s%10;e+=k<4;w+=4<=k<7;l+=4<=k<6
    return n,e,w,l

def ints(x):
    v=list(dict.fromkeys(map(int,x.split(','))))
    if min(v)<1:raise argparse.ArgumentTypeError('positive integers required')
    return v

def read(p):
    try:return Path(p).read_text().strip()
    except OSError:return None

def kv(line):return dict(re.findall(r'(\w+)=([\d.]+)',line))
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--project',type=Path,default=Path('.'));p.add_argument('--output',type=Path,default=Path('benchmark_results'));p.add_argument('--servers',type=ints,default=[1,5,10]);p.add_argument('--workers',type=ints,default=[1,2,4,8]);p.add_argument('--capacities',type=ints,default=[256]);p.add_argument('--records',type=int,default=50000);p.add_argument('--trials',type=int,default=5);p.add_argument('--warmups',type=int,default=1);p.add_argument('--seed',type=int,default=123);p.add_argument('--delay-us',type=int,default=0);p.add_argument('--timeout',type=int,default=180);p.add_argument('--profile',choices=['classic','rich'],default='classic');a=p.parse_args()
    if max(a.servers)>10 or max(a.workers)>64 or 1 not in a.workers or max(a.capacities)>1000000 or not 1<=a.records<=10000000 or a.trials<1 or a.warmups<0 or a.timeout<1 or not 0<=a.seed<=2147483647 or not 0<=a.delay_us<=1000000:p.error('invalid range; workers must include 1')
    root=a.project.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    if not all((root/f).is_file() for f in ('bin/collector','bin/loggen')):p.error('run make in project first')
    if a.profile=='rich':
        probe=subprocess.run([str(root/'bin/loggen'),'--stdout','1','10',str(a.seed)],capture_output=True,text=True,timeout=10)
        if probe.returncode or len(probe.stdout.splitlines())!=10:p.error('install rich generator.c and rebuild first')
    counts={i:expected(i,a.records,a.seed) for i in range(1,max(a.servers)+1)};cases=list(itertools.product(a.servers,a.workers,a.capacities));rng=random.Random(2026)
    meta={k:str(v) if isinstance(v,Path) else v for k,v in vars(a).items()};meta.update(platform=platform.platform(),cpu_affinity=sorted(os.sched_getaffinity(0)),cpu_quota=read('/sys/fs/cgroup/cpu.max'),memory_limit=read('/sys/fs/cgroup/memory.max'),cpu_model=next((x.split(':',1)[1].strip() for x in (read('/proc/cpuinfo') or '').splitlines() if x.startswith('model name')),None),binary_sha256={f:hashlib.sha256((root/f).read_bytes()).hexdigest() for f in ('bin/collector','bin/loggen')},work_us=0,note='Collector CPU/RSS only; wall time includes startup and transport; alert times depend on scheduling.')
    (out/'environment.json').write_text(json.dumps(meta,indent=2)+'\n')
    data=[];fields='servers workers capacity trial records_per_server seed delay_us profile processed seconds external_wall_seconds throughput cpu_percent peak_rss_kb queue_peak errors warns alerts suppressed'.split();env=os.environ.copy();env['OSLAB_WORKLOAD']=a.profile
    with (out/'raw.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=fields);writer.writeheader()
        for trial in range(1-a.warmups,a.trials+1):
            ordered=cases[:];rng.shuffle(ordered)
            for n,w,c in ordered:
                cmd=['./bin/collector',str(n),str(w),str(c),str(a.records),str(a.delay_us),str(a.seed),'0'];start=time.monotonic();proc=subprocess.Popen(cmd,cwd=root,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,start_new_session=True)
                try:text,err=proc.communicate(timeout=a.timeout)
                except subprocess.TimeoutExpired:os.killpg(proc.pid,signal.SIGKILL);proc.communicate();raise RuntimeError(f'timeout: {cmd}')
                wall=time.monotonic()-start
                if proc.returncode:raise RuntimeError(f'exit {proc.returncode}: {cmd}\n{err}\n{text[-2000:]}')
                rows={int(line.split()[1]):kv(line) for line in text.splitlines() if line.startswith('SERVER ')};sums=[kv(line) for line in text.splitlines() if line.startswith('SUMMARY ')]
                if len(sums)!=1 or set(rows)!=set(range(1,11)):raise RuntimeError('invalid output contract')
                d=sums[0];sec=float(d['seconds']);processed=int(d['processed']);peak=int(d['peak'])
                if not(processed==n*a.records==int(d['accepted']) and int(d['failed'])==0 and int(d['interrupted'])==0 and 0<=peak<=c and sec>0):raise RuntimeError(f'invalid summary: {d}')
                for i,r in rows.items():
                    got=tuple(int(r[k]) for k in ('total','errors','warns'));want=counts[i][:3] if i<=n else (0,0,0)
                    if got!=want:raise RuntimeError(f'server {i}: expected {want}, got {got}')
                if trial<=0:continue
                row=dict(servers=n,workers=w,capacity=c,trial=trial,records_per_server=a.records,seed=a.seed,delay_us=a.delay_us,profile=a.profile,processed=processed,seconds=sec,external_wall_seconds=wall,throughput=processed/sec,cpu_percent=100*float(d['cpu_seconds'])/sec,peak_rss_kb=int(d['rss_kb']),queue_peak=peak,errors=sum(int(r['errors']) for r in rows.values()),warns=sum(int(r['warns']) for r in rows.values()),alerts=sum(int(r[k]) for r in rows.values() for k in ('error_alerts','login_alerts')),suppressed=sum(int(r[k]) for r in rows.values() for k in ('error_suppressed','login_suppressed')));data.append(row);writer.writerow(row);f.flush()
            print(f'round {trial}: {len(data)}/{a.trials*len(cases)} measured trials',flush=True)
    med={case:st.median(r['seconds'] for r in data if (r['servers'],r['workers'],r['capacity'])==case) for case in cases}
    with (out/'summary.csv').open('w',newline='') as f:
        writer=csv.writer(f);writer.writerow('servers workers capacity trials records_total median_seconds median_throughput min_throughput max_throughput throughput_stdev median_cpu_percent median_peak_rss_kb median_queue_peak speedup_vs_1 parallel_efficiency'.split())
        for n,w,c in sorted(cases):
            rr=[r for r in data if (r['servers'],r['workers'],r['capacity'])==(n,w,c)];tp=[r['throughput'] for r in rr];sp=med[n,1,c]/med[n,w,c];writer.writerow([n,w,c,len(rr),n*a.records,med[n,w,c],st.median(tp),min(tp),max(tp),st.stdev(tp) if len(tp)>1 else 0,st.median(r['cpu_percent'] for r in rr),st.median(r['peak_rss_kb'] for r in rr),st.median(r['queue_peak'] for r in rr),sp,sp/w])
    print(f'Wrote {out}/raw.csv, summary.csv, environment.json')
if __name__=='__main__':main()
