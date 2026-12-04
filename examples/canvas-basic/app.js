/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const canvas=document.getElementById('plot'),ctx=canvas.getContext('2d');
const status=document.getElementById('status'),level=document.getElementById('level');
let revision=0;
const badge=new Path2D();badge.roundRect(0,0,72,24,8);
const badges=new Path2D();badges.addPath(badge,{e:112,f:84});badges.addPath(badge,{e:196,f:84});
const tile=document.createElement('canvas');tile.width=tile.height=4;
const tileContext=tile.getContext('2d');
if(tileContext){tileContext.fillStyle='#f3bc77';tileContext.fillRect(0,0,4,4);
  tileContext.fillStyle='#4dc5b1';tileContext.fillRect(2,0,2,2);tileContext.fillRect(0,2,2,2);}
const texture=ctx&&ctx.createPattern(tile,'repeat');
if(texture)texture.setTransform({a:2,d:2});
const opaque=document.createElement('canvas');opaque.width=2;opaque.height=1;
const opaqueContext=opaque.getContext('2d',{alpha:false});
if(opaqueContext){opaqueContext.fillStyle='rgba(255,255,255,.5)';opaqueContext.fillRect(1,0,1,1);}
function draw(){
  if(!ctx){status.textContent='2D drawing is unavailable in this build';return;}
  ctx.resetTransform();ctx.clearRect(0,0,canvas.width,canvas.height);
  ctx.fillStyle='#203246';ctx.fillRect(0,0,320,180);
  ctx.save();ctx.setLineDash([8,4]);ctx.lineWidth=2;ctx.strokeStyle='#f3bc77';
  ctx.beginPath();ctx.moveTo(104,8);ctx.lineTo(264,8);ctx.stroke();ctx.restore();
  ctx.fillStyle='#4dc5b1';
  for(let i=0;i<24;i++){
    const height=(20+Math.sin(i*.53+revision*.2)*15+i*2)*Number(level.value)/100;
    ctx.fillRect(12+i*12,166-height,8,height);
  }
  ctx.save();ctx.translate(42,38);ctx.rotate(revision*.12);ctx.fillStyle='#7fa7ff';ctx.globalAlpha=.7;
  ctx.fillRect(-20,-20,40,40);ctx.rotate(Math.PI/4);ctx.fillRect(-20,-20,40,40);ctx.restore();
  ctx.save();ctx.fillStyle='#f3bc77';ctx.fillRect(112,18,32,24);
  ctx.globalCompositeOperation='multiply';ctx.fillStyle='#7fa7ff';ctx.fillRect(128,18,32,24);ctx.restore();
  ctx.beginPath();ctx.moveTo(90,70);ctx.bezierCurveTo(140,5,170,80,230,24);
  ctx.strokeStyle='#f3bc77';ctx.lineWidth=2;ctx.stroke();
  ctx.beginPath();ctx.arc(240,48,16,0,2*Math.PI);ctx.stroke();
  ctx.save();ctx.beginPath();ctx.arc(80,100,14,0,2*Math.PI);ctx.clip();
  ctx.fillStyle='#7fa7ff';ctx.fillRect(60,80,40,40);ctx.fillStyle='#f3bc77';
  for(let i=0;i<5;i++)ctx.fillRect(64+i*8,80,4,40);
  ctx.restore();
  ctx.fillStyle='#4dc5b1';ctx.fill(badges);
  ctx.save();ctx.fillStyle='#10212b';ctx.font='11px sans-serif';ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.fillText('Aster',148,96);ctx.fillText('文字',232,96);ctx.restore();
  if(!ctx.isPointInPath(badges,144,96)||ctx.isPointInPath(badges,190,96))throw Error('Path2D hit geometry');
  const image=new ImageData(32,24);
  for(let y=0;y<24;y++)for(let x=0;x<32;x++){
    const i=4*(y*32+x),on=((x>>2)+(y>>2)+revision)%2===0;
    image.data[i]=on?255:31;image.data[i+1]=on?190:85;image.data[i+2]=on?100:128;image.data[i+3]=255;
  }
  ctx.putImageData(image,274,16);
  ctx.save();ctx.imageSmoothingEnabled=false;ctx.drawImage(tile,274,52,32,24);
  ctx.imageSmoothingEnabled=true;ctx.drawImage(tile,0,0,2,2,274,84,32,24);ctx.restore();
  const ramp=ctx.createLinearGradient(112,60,204,60);
  ramp.addColorStop(0,'#4dc5b1');ramp.addColorStop(.5,'#7fa7ff');ramp.addColorStop(1,'#f3bc77');
  ctx.fillStyle=ramp;ctx.fillRect(112,60,92,10);
  if(texture){ctx.fillStyle=texture;ctx.fillRect(112,72,92,8);}
  ctx.save();ctx.imageSmoothingEnabled=false;ctx.drawImage(opaque,224,72,40,8);ctx.restore();
  revision++;status.textContent='Update '+revision+' · level '+level.value;
}
document.getElementById('draw').addEventListener('click',draw);
document.getElementById('clear').addEventListener('click',()=>{if(ctx)ctx.clearRect(0,0,320,180);status.textContent='Cleared';});
level.addEventListener('input',draw);draw();
