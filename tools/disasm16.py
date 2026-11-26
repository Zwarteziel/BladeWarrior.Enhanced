# disassemble 16-bit code from a memory dump: dis.py dump seg off count
import sys, capstone
mem=open(sys.argv[1],'rb').read()
seg=int(sys.argv[2],16); off=int(sys.argv[3],16); n=int(sys.argv[4]) if len(sys.argv)>4 else 40
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
base=seg*16
code=mem[base+off:base+off+n*8]
for i,ins in enumerate(md.disasm(code, off)):
    if i>=n: break
    print('%04X:%04X  %-8s %s'%(seg,ins.address,ins.mnemonic,ins.op_str))
