// Encode the intact PNG as a complete D2R sRGB BC3 texture.
// Test alternative 565 endpoints to keep the low light gradients neutral.
import {readFileSync,writeFileSync} from 'node:fs'
import {execFileSync} from 'node:child_process'
const [ff,source,header,output]=process.argv.slice(2)
const levels=13
const table=Buffer.alloc(36+8*levels)
readFileSync(header).copy(table,0,0,36)
table.writeUInt32LE(4096,8)
table.writeUInt32LE(2048,12)
table.writeUInt32LE(levels,28)
table[7]=levels
const files=[table]
const {round,min,max}=Math
const clr=new Float64Array(48),palette=new Float64Array(12)
const to5=r=>min(31,max(0,round(r*31/255))),to6=g=>min(63,max(0,round(g*63/255)))
const rgb=(r,g,b)=>(to5(r)<<11)|(to6(g)<<5)|to5(b)
const decode=(p,i)=>{
    let r=p>>11,g=p>>5&63,b=p&31
    palette[i]=(r<<3)|(r>>2);palette[i+1]=(g<<2)|(g>>4);palette[i+2]=(b<<3)|(b>>2)
}
let best,p0,p1,indices
function fit(a,b){
    decode(a,0);decode(b,3)
    for(let j=0;j<3;j++){
        palette[6+j]=(2*palette[j]+palette[3+j])/3
        palette[9+j]=(palette[j]+2*palette[3+j])/3
    }
    let err=0,code=0
    for(let k=0;k<16;k++){
        const r=clr[3*k],g=clr[3*k+1],b=clr[3*k+2]
        let low=1e9,m=0
        for(let j=0;j<4;j++){
            const x=palette[3*j]-r,y=palette[3*j+1]-g,z=palette[3*j+2]-b
            const d=x*x+1.4*y*y+.85*z*z+.45*((x-y)**2+(y-z)**2)
            if(d<low){low=d;m=j}
        }
        err+=low
        if(err>=best)return
        code|=m<<(k*2)
    }
    best=err;p0=a;p1=b;indices=code>>>0
}
let offset=table.length
for(let i=0;i<levels;i++){
    let w=max(1,4096>>i),h=max(1,2048>>i)
    const raw=execFileSync(ff,['-loglevel','error','-i',source,'-frames:v','1','-vf','scale='+w+':'+h+':flags=lanczos','-f','rawvideo','-pix_fmt','rgb24','pipe:1'],{maxBuffer:32*1024*1024})
    if(raw.length!==w*h*3)throw Error('Unexpected mip size')
    const out=Buffer.alloc(max(4,w)*max(4,h))
    let n=0
    for(let y=0;y<h;y+=4)for(let x=0;x<w;x+=4){
        let top=-1,bot=1e5,hi=0,lo=0
        for(let j=0;j<16;j++){
            const s=(min(h-1,y+(j>>2))*w+min(w-1,x+(j&3)))*3
            const r=raw[s],g=raw[s+1],b=raw[s+2],l=3*r+5*g+2*b
            const t=j*3
            clr[t]=r;clr[t+1]=g;clr[t+2]=b
            if(l<bot){bot=l;lo=t}if(l>top){top=l;hi=t}
        }
        best=1e12
        const r=clr[hi],g=clr[hi+1],b=clr[hi+2],R=clr[lo],G=clr[lo+1],B=clr[lo+2]
        const u=rgb(r,g,b),v=rgb(R,G,B)
        fit(u,v)
        for(const d of [-3,3]){
            const a=rgb(r+d,g+d,b+d),c=rgb(R+d,G+d,B+d)
            fit(a,v);fit(u,c);fit(a,c);fit(a,rgb(R-d,G-d,B-d))
        }
        fit(rgb(2*r-R,2*g-G,2*b-B),rgb(2*R-r,2*G-g,2*B-b))
        out.writeUInt16LE(65535,n)
        out.writeUInt16LE(p0,n+8);out.writeUInt16LE(p1,n+10);out.writeUInt32LE(indices,n+12)
        n+=16
    }
    table.writeUInt32LE(n,36+8*i);table.writeUInt32LE(offset-40-8*i,40+8*i)
    offset+=n
    files.push(out)
}
writeFileSync(output,Buffer.concat(files))
console.log(offset,'bytes')
