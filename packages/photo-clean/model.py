#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# model.py STATE_DICT: FFDNet for color photos (Kai Zhang, MIT; ffdnet_color.pth of
# github.com/cszn/KAIR, saved again as a plain state dict) as ncnn files with 16-bit weights.
import torch,struct,sys,numpy as np
d=torch.load(sys.argv[1],weights_only=True); N=12
p=['7767517',f'{N+1} {N+1}','Input in 0 1 b0']; b=b''
for i in range(N):
    w,s=d[f'model.{2*i}.weight'],d[f'model.{2*i}.bias']; n=w.numel()
    p.append(f'Convolution c{i} 1 1 b{i} b{i+1} 0={w.shape[0]} 1=3 4=1 5=1 6={n}'+(' 9=1' if i<N-1 else ''))
    x=w.numpy().astype('<f2').tobytes(); x+=b'\0'*(-len(x)%4); b+=struct.pack('<I',0x01306B47)+x+s.numpy().astype('<f4').tobytes()
open('ffdnet.param','w').write('\n'.join(p)+'\n'); open('ffdnet.bin','wb').write(b); print(len(b))
