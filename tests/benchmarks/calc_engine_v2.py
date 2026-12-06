"""Local interpreter benchmark. Measures process startup plus a fixed workload.

No threshold or universal speedup is inferred. Compare identical programs and
record medians, compiler artifacts and all samples before updating installation.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time

WORKLOADS = {
    'repeat_parse_ast_5000': 'para(va i=0;i<5000;i++){calc.expressao("(x+2)^5+(x+3)^4+(x+4)^3+(x+5)^2")}',
    'repeat_parse_evaluate_500': 'para(va i=0;i<500;i++){calc.avaliar("x^2+2*x+1",{x:i})}',
    'exact_rational_500': 'va a=calc.racional(1234567,7654321)\npara(va i=0;i<500;i++){calc.somar(a,a)}',
    'statistics_variance_500': 'para(va i=0;i<500;i++){calc.estatistica.variancia([1,2,3,4,5,6,7,8,9])}',
}

def benchmark(executable, workload):
    samples=[]
    with tempfile.TemporaryDirectory(prefix='jls-calc-bench-') as directory:
        file=Path(directory)/'bench.jls'
        file.write_text('import #calc\n'+workload+'\nmostrar("BENCH_OK")\n',encoding='utf8')
        for iteration in range(6):
            start=time.perf_counter()
            result=subprocess.run([str(executable),'--no-color','run',str(file)],cwd=directory,
                                  capture_output=True,text=True,encoding='utf8',timeout=60,
                                  env=os.environ|{'JLS_NO_UPDATE_CHECK':'1'})
            elapsed=time.perf_counter()-start
            if result.returncode or result.stdout.strip()!='BENCH_OK':
                raise RuntimeError(result.stdout+result.stderr)
            if iteration:samples.append(elapsed)
    return {'seconds':samples,'median_seconds':statistics.median(samples)}

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--baseline',type=Path,required=True)
    parser.add_argument('--candidate',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    results={'platform':platform.platform(),'measurement':'wall time, process startup included; 1 warmup + 5 samples', 'artifacts':{}}
    for name,executable in [('baseline',args.baseline.resolve()),('candidate',args.candidate.resolve())]:
        results['artifacts'][name]={'executable':str(executable),'sha256':hashlib.sha256(executable.read_bytes()).hexdigest(),
                                  'workloads':{key:benchmark(executable,code) for key,code in WORKLOADS.items()}}
    args.output.write_text(json.dumps(results,indent=2)+'\n',encoding='utf8')
    print(json.dumps(results,indent=2))
