import argparse, gzip, json, re, resource, subprocess, tempfile
from pathlib import Path
p=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description='Audit a locally built warm-boot asset for FP/NEON instructions in /init')
parser.add_argument('asset', type=Path, help='path to your own built asset, with adjacent .json component manifest')
asset=parser.parse_args().asset
raw=asset.read_bytes();rows=json.loads(Path(str(asset)+'.json').read_text())['components']
cpio=gzip.decompress(raw[rows[9]['offset']:rows[9]['offset']+rows[9]['bytes']])
pos=0;init=None
while pos+110<=len(cpio):
 h=cpio[pos:pos+110];assert h[:6]==b'070701'
 size=int(h[54:62],16);n=int(h[94:102],16)
 name=cpio[pos+110:pos+110+n-1].decode()
 off=(pos+110+n+3)&~3
 if name=='init':init=cpio[off:off+size]
 pos=(off+size+3)&~3
 if name=='TRAILER!!!':break
assert init and init[:4]==b'\x7fELF'
blacklist=('1c400000','239a5848','20200000','25a00000','18e00000','203a5848','1cc00000','22400000','14000000','1b5a5848','0ac00000','ac00000','121a5848','0ea00000','ea00000','15fa5848','12800000','18000000','14200000','17e00000','1f3a5848','1bc00000','21400000','1d600000','24ba5848','26c00000','1ec00000','261a5848','22a00000','28200000','15400000','1c9a5848','19200000','1ea00000','09000000','9000000','105a5848','0ce00000','12600000','1a600000','21ba5848','1e400000','23c00000')
for f in p.glob('*.c'):
 s=f.read_text().lower()
 for token in blacklist:assert token not in s,(f.name,token)
def limit():
 resource.setrlimit(resource.RLIMIT_CPU,(10,10));resource.setrlimit(resource.RLIMIT_AS,(256<<20,256<<20))
with tempfile.TemporaryDirectory(prefix='v159-init-nofp-') as td:
 q=Path(td)/'init';q.write_bytes(init)
 sym=subprocess.check_output(['llvm-nm-19','-n',str(q)],text=True,timeout=5,preexec_fn=limit)
 m=re.search(r'^([0-9a-f]+) T v109_fp_neon_step$',sym,re.M);assert m
 dis=subprocess.check_output(['llvm-objdump-19','-d','--stop-address=0x'+m.group(1),str(q)],text=True,timeout=15,preexec_fn=limit)
instructions=re.findall(r'^\s*[0-9a-f]+:\s+[0-9a-f]{8}\s+([^\n]+)$',dis,re.M)
assert len(instructions)>10000,len(instructions)
suspects=[x for x in instructions if re.search(r'\b(?:[vqdshb][0-9]+|fpcr|fpsr)\b|\b(?:fadd|fsub|fmul|fdiv|fmov|fcmp|scvtf|ucvtf|ld1|st1|movi|dup)\b',x)]
assert not suspects,suspects[:10]
print(f'V159_C_ONLY_NOFP_PASS instructions={len(instructions)} C_files={len(list(p.glob("*.c")))} init_bytes={len(init)}')
