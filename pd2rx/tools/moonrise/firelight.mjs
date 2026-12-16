// Regenerate the door and first window light strips for the existing locked Moonrise camera.
// Pass a copy of the layout plus the four non-light sprites under a new files folder.
import {readFileSync,writeFileSync,existsSync} from 'node:fs'
import {join} from 'node:path'
import assert from 'node:assert/strict'
const root=process.argv[2]
const layout=JSON.parse(readFileSync(join(root,'data/global/ui/layouts/mainmenupanelhd.json'),'utf8'))
const dir=join(root,'data/hd/global/ui/px_cathedral')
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
    const widget=layout.children.find(o=>o.fields?.filename==='px_cathedral/'+name)
    const {rect,fps}=widget.fields
    assert(fps===14 && rect.scale===1.5)
    const X=640+rect.x/3,Y=rect.y/3
    for(const k of [1,2]){
        const w=w0*k,h=h0*k,width=N*w
        assert(width<=16384)
        const buf=Buffer.alloc(40+width*h*4)
        buf.write('SpA1')
        buf.writeUInt16LE(31,4);buf.writeUInt16LE(w,6)
        for(const [pos,n] of [[8,width],[12,h],[20,N]])buf.writeUInt32LE(n,pos)
        let peak=0
        for(let j=0;j<h;j++)for(let i=0;i<w;i++){
            const dx=(i+.5)/k,dy=(j+.5)/k
            const x=(X+dx-48)/S,y=(Y+dy-4)/S
            // Extinction before every horizontal and vertical texture boundary.
            const edge=soft(1,6,min(dx,dy,w0-dx,h0-dy))
            if(!edge)continue
            const light=shade(x,y)
            for(let n=0;n<N;n++){
                const t=2*PI*n/N
                const [energy,heat]=light(t)
                const q=norm(heat)
                const a=min(.985,Math.pow(norm(energy),.47))*edge
                const b=40+4*(j*width+n*w+i)
                buf[b]=255
                buf[b+1]=Math.round(29+127*q)
                buf[b+2]=Math.round(4+43*q*q)
                buf[b+3]=Math.round(a*255)
                peak=max(peak,a)
            }
        }
        const path=join(dir,name+(k===1?'.lowend':'')+'.sprite')
        assert(!existsSync(path))
        writeFileSync(path,buf)
        console.log(name,w,h,peak.toFixed(3))
    }
}
// The core stays inside the sill. No animated emissive coverage on a tread.
strip('threshold',96,92,(x,y)=>{
    const bottom=553.7-.021*(x-461)
    const stop=soft(bottom+1.05,bottom-.28,y)
    const gap=g(y-bottom+1.06,1.45)*soft(419,444,x)*soft(502,486,x)
    const joint=(a,w)=>g(x-a,w)
    const center=joint(464.5,1.12)*g(y-535,21)
    const edges=(.64*joint(441,1.5)+.84*joint(492,1.8))*g(y-534,20)
    const wood=(.87+.085*cos(.47*x+.04*y)+.045*cos(1.17*y))*soft(420,434,x)*soft(509,494,x)
    const glow=.46*g(x-484,15)*g(y-537,20)+.26*g(x-439,11)*g(y-527,22)+.21*g(x-466,29)*g(y-529,34)
    const haze=.146*g(x-465,32)*g(y-531,26)+.055*g(x-467,43)*g(y-517,42)
    const hot=.91*gap+.84*center+.64*edges
    return t=>{
        const p=warm(t,0)
        const core=hot*(.88+.08*sin(3*t+.04*y)+.04*sin(6*t-.3*x))
        const light=(core+.71*glow*wood+haze)*p*stop
        return [light,(1.15*core+.49*glow+.1*haze)*(.45+.65*p)]
    }
})
// Positions are measured along the individual slits, in original reference coordinates.
const windows=[
    ['west',[562.6,566.7,572.3,577.4],451,12,463,1.18,1.0],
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
        const side=1
        return t=>{
            const p=warm(t,.175+.18*i)
            const hot=.87*core*g(v-.14*sin(2*t-.45*i),.9)
            return [gain*(hot+pool+bloom)*p*side,(.86*hot+.93*pool+.12*bloom)*(.55+.52*p)]
        }
    })
}
