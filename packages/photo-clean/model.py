#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# model.py CHECKPOINT: PMRID (Megvii, Apache-2.0; models/torch_pretrained.ckp of github.com/MegEngine/PMRID)
# as ncnn files with 16-bit weights.
import torch,struct,sys,collections
d=torch.load(sys.argv[1],map_location='cpu',weights_only=True)
L=[];B=b'';cnt=0;used=set()
def lay(t,ins,params):
    global cnt
    cnt+=1;o=f'b{cnt}';L.append([t,f'l{cnt}',list(ins),[o],params]);return o
def put(w,b):
    global B
    x=w.numpy().astype('<f2').tobytes();x+=b'\0'*(-len(x)%4);B+=struct.pack('<I',0x01306B47)+x
    if b is not None:B+=b.numpy().astype('<f4').tobytes()
def w(n): used.add(n);return d[n]
def conv(x,n,k,stride=1,act=0,sep=True):
    p=k//2
    if sep:
        a=w(n+'.depthwise.weight');c=a.shape[0];x=lay('ConvolutionDepthWise',[x],f'0={c} 1={k} 3={stride} 4={p} 5=0 6={a.numel()} 7={c}');put(a,None)
        a=w(n+'.pointwise.weight');x=lay('Convolution',[x],f'0={a.shape[0]} 1=1 5=1 6={a.numel()}'+(' 9=1' if act else ''));put(a,w(n+'.pointwise.bias'))
    else:
        a=w(n+'.conv.weight');x=lay('Convolution',[x],f'0={a.shape[0]} 1={k} 3={stride} 4={p} 5=1 6={a.numel()}'+(' 9=1' if act else ''));put(a,w(n+'.conv.bias'))
    return x
add=lambda a,b:lay('BinaryOp',[a,b],'0=0')
def stage(x,n,blocks):
    for i in range(blocks):
        s=2 if i==0 else 1;m=f'{n}.{i}'
        p=conv(x,m+'.proj',3,2) if i==0 else x
        x=lay('ReLU',[add(conv(conv(x,m+'.conv1',5,s,1),m+'.conv2',5),p)],'')
    return x
def dblock(x,n): return add(conv(conv(x,n+'.conv0',3,1,1),n+'.conv1',3),x)
def dec(x,skip,n):
    x=dblock(x,n+'.decode_conv');a=w(n+'.upsample.weight')
    x=lay('Deconvolution',[x],f'0={a.shape[1]} 1=2 3=2 5=1 6={a.numel()}');put(a.transpose(0,1).contiguous(),w(n+'.upsample.bias'))
    return add(x,conv(skip,n+'.proj_conv',3,1,1))
L.append(['Input','in',[],['b0'],''])
c0=conv('b0','conv0',3,act=1,sep=False);c1=stage(c0,'enc1',2);c2=stage(c1,'enc2',2);c3=stage(c2,'enc3',4);c4=stage(c3,'enc4',4)
x=conv(c4,'encdec',3,act=1);x=dec(x,c3,'dec1');x=dec(x,c2,'dec2');x=dec(x,c1,'dec3');x=dec(x,c0,'dec4')
x=conv(dblock(x,'out0'),'out1',3,sep=False);x=add('b0',x);assert used==set(d),set(d)-used
uses=collections.Counter(i for l in L for i in l[2]);out=[];n={}
for l in L:
    l[2]=[(f'{i}_{n.__setitem__(i,n.get(i,-1)+1) or n[i]}' if uses[i]>1 else i) for i in l[2]];out.append(l)
    o=l[3][0]
    if uses[o]>1: out.append(['Split','s'+o,[o],[f'{o}_{k}' for k in range(uses[o])],''])
    if o==x: l[3]=['out']
blobs=sum(len(l[3]) for l in out)
open('pmrid.param','w').write('7767517\n%d %d\n'%(len(out),blobs)+''.join(f'{t} {nm} {len(i)} {len(o)} {" ".join(i+o)} {p}\n' for t,nm,i,o,p in out))
open('pmrid.bin','wb').write(B);print(len(out),'layers',len(B),'bytes')
