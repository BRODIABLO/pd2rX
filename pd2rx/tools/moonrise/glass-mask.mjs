// Run with Node in an empty directory to build Moonrise's world-space glass textures.
// Stained-glass patterns are sampled in the coordinate system of the 1526 x 1031 reference.
import {writeFileSync} from 'node:fs'
const header=Buffer.from('3c4445283d00020a00010000000100000100000000000000000000000900000004000000','hex')
const lights=[['nave',492,288],['east',542,297],['choir',577,301]]
const {round,floor}=Math
const res=256, start=[500,256]
const map=new Float32Array(res*res)
const {cos,sin,exp,min,max,PI,sqrt}=Math
const S=720/1031,N=84
const norm=x=>max(0,min(1,x))
const soft=(a,b,x)=>{const q=norm((x-a)/(b-a));return q*q*(3-2*q)}
const g=(x,w)=>exp(-.5*(x/w)**2)
const warm=(t,lag)=>{
    const phi=t-lag+.112*sin(t-lag-.6)-.046*sin(2*t)
    const flame=.5-.5*cos(phi)
    return .025+.925*flame+.055*flame*(.6*sin(5*t-2*lag)+.4*sin(8*t+.6+lag))
}

function strip(name,w0,h0,shade){
    if(name==='west')return
    const [,X,Y]=lights.find(l=>l[0]===name)
    for(let j=0;j<2*h0;j++)for(let i=0;i<2*w0;i++){
        const col=2*(X-start[0])+i, row=2*(Y-start[1])+j
        if(col<0||row<0||col>=res||row>=res)continue
        const dx=(i+.5)/2,dy=(j+.5)/2
        const edge=soft(1,6,min(dx,dy,w0-dx,h0-dy))
        if(!edge)continue
        const light=shade((X+dx-48)/S,(Y+dy-4)/S)
        let a=0,heat=0
        for(let n=0;n<N;n++){
            const [energy,h]=light(2*PI*n/N)
            a=max(a,round(255*min(.985,Math.pow(norm(energy),.47))*edge)/255)
            heat=max(heat,(round(29+127*norm(h))-29)/127)
        }
        const idx=row*res+col
        map[idx]=max(map[idx],a**1.38*(.65+.35*heat)*min(1,col/14,(255-col)/14))
    }
}
// Positions are measured along the individual slits, in original reference coordinates.
const windows=[
    ['west',[562.6,566.7,572.3,577.4],451,12,463,1.18,1.0],
    ['nave',[669.5,674.5,679.5,684.3,689.0],459,16,481,1.34,1.0],
    ['east',[741.4,745.7,751.1,754.8],475,11.6,490,1.22,.88],
    ['choir',[791.4,795.7,800.4,804.5],481,11.8,496,1.12,.74]
]
for(const [i,[name,slits,center,h,sill,w,gain]] of windows.entries()){
    const cx=(slits[0]+slits.at(-1))*.5
    strip(name,56,70,(x,y)=>{
        const v=(y-center)/h,u=x-cx
        let panes=0
        for(const [n,c] of slits.entries())panes=max(panes,g(x-c-.02*(y-center),w)*(1-.091*n))
        const bars=(1-.66*g(v+.43,.086))*(1-.42*g(v-.29,.07))
        const core=panes*bars*soft(sill+1,sill-3,y)*soft(-2.7,-1.1,v)
        const pool=.25*g(u,9.3)*g(v,1.08)
        const bloom=.172*g(u,14)*g(v,1.48)+.058*g(u,23)*g(v,1.84)
        const side=name==='choir'?soft(807.7,802,x):name==='east'?soft(786,759,x):1
        return t=>{
            const p=warm(t,.175+.18*i)
            const hot=.87*core*g(v-.14*sin(2*t-.45*i),.9)
            return [gain*(hot+pool+bloom)*p*side,(.86*hot+.93*pool+.12*bloom)*(.55+.52*p)]
        }
    })
}
function encode(name,a,n){
    const levels=1+Math.log2(n), table=Buffer.alloc(36+8*levels)
    header.copy(table)
    table.writeUInt32LE(n,8);table.writeUInt32LE(n,12);table.writeUInt32LE(levels,28)
    table[7]=levels
    const blocks=[table]
    let offset=table.length
    for(let i=0;i<levels;i++){
        const buf=Buffer.alloc(max(n,4)**2)
        let ptr=0
        for(let y=0;y<n;y+=4)for(let x=0;x<n;x+=4){
            let lo=1,hi=0,code=0
            const pix=[]
            for(let p=0;p<16;p++){
                const t=a[min(n-1,y+(p>>2))*n+min(n-1,x+(p&3))]
                pix.push(t);lo=min(lo,t);hi=max(hi,t)
            }
            const rgb=v=>round(v*31)*2049+round(v*63)*32
            buf.writeUInt16LE(65535,ptr)
            buf.writeUInt16LE(rgb(hi),ptr+8)
            buf.writeUInt16LE(rgb(lo),ptr+10)
            if(hi>lo)for(let p=0;p<16;p++)code|=[1,3,2,0][round((pix[p]-lo)/(hi-lo)*3)]<<(p*2)
            buf.writeUInt32LE(code>>>0,ptr+12)
            ptr+=16
        }
        const d=36+8*i
        table.writeUInt32LE(ptr,d);table.writeUInt32LE(offset-d-4,d+4)
        blocks.push(buf);offset+=ptr
        if(n>1){
            const r=new Float32Array(n*n/4)
            for(let y=0;y<n;y++)for(let x=0;x<n;x++)r[(y>>1)*(n>>1)+(x>>1)]+=.25*a[y*n+x]
            a=r;n/=2
        }
    }
    writeFileSync(name+'.texture',Buffer.concat(blocks),{flag:'wx'})
}
encode('glass',map,res)
encode('unit',new Float32Array(16).fill(1),4)
