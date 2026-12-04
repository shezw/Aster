/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const ready=image=>new Promise((resolve,reject)=>{const timer=setTimeout(()=>reject(Error('image timeout')),1500);image.onload=()=>{clearTimeout(timer);resolve();};image.onerror=()=>{clearTimeout(timer);reject(Error('image failed'));};});
let cachedImage;
promise_setup(async()=>{cachedImage=new Image();const done=ready(cachedImage);cachedImage.src='wide.png';await done;});
const cases=[
 ['natural inline','',{},80,40],
 ['natural block','display:block',{},80,40],
 ['HTML width','',{width:'100'},100,50],
 ['HTML height','',{height:'30'},60,30],
 ['HTML width and height','',{width:'120',height:'30'},120,30],
 ['CSS auto overrides HTML width','width:auto',{width:'120'},80,40],
 ['CSS width overrides HTML width','width:60px',{width:'120'},60,30],
 ['CSS height','height:30px',{},60,30],
 ['width percentage','width:50%',{},150,75],
 ['HTML percentage','',{width:'50%'},150,75],
 ['max width preserves ratio','max-width:40px',{},40,20],
 ['max height preserves ratio','max-height:10px',{},20,10],
 ['min width preserves ratio','min-width:100px',{},100,50],
 ['min height preserves ratio','min-height:60px',{},120,60],
 ['conflicting min/max','min-width:100px;max-height:20px',{},100,20],
 ['border box width','width:100px;box-sizing:border-box;border:5px solid;padding:5px',{},100,60],
 ['absolute opposing insets do not stretch image','position:absolute;left:10px;right:10px;top:10px;bottom:10px',{},80,40],
 ['fixed width','position:fixed;width:120px;left:10px;top:10px',{},120,60],
 ['zero width','width:0',{},0,0],
 ['fractional dimensions','width:11.5px',{},11.5,5.75]
];
for(const [name,style,attrs,width,height] of cases)promise_test(async t=>{
    const parent=document.createElement('div');parent.style.cssText='position:relative;width:300px;height:200px;font-size:0;line-height:0';document.body.appendChild(parent);t.add_cleanup(()=>parent.remove());
    const image=new Image();for(const name of Object.keys(attrs))image.setAttribute(name,attrs[name]);image.style.cssText=style;parent.appendChild(image);const done=ready(image);image.src='wide.png';await done;
    const rect=image.getBoundingClientRect();assert_approx_equals(rect.width,width,.025);assert_approx_equals(rect.height,height,.025);
    const extra=name==='border box width'?20:0;assert_equals(image.width,Math.round(width-extra));assert_equals(image.height,Math.round(height-extra));
},name);
promise_test(async t=>{
    const parent=document.createElement('div');parent.style.cssText='display:flex;align-items:flex-start;width:300px';document.body.appendChild(parent);t.add_cleanup(()=>parent.remove());
    const image=new Image();image.style.flex='1';parent.appendChild(image);const done=ready(image);image.src='wide.png';await done;
    const rect=image.getBoundingClientRect();assert_approx_equals(rect.width,300,.025);assert_approx_equals(rect.height,150,.025);
},'Flexbox image growth preserves natural ratio');
promise_test(async t=>{
    const parent=document.createElement('div');parent.style.cssText='width:300px';document.body.appendChild(parent);t.add_cleanup(()=>parent.remove());
    const image=new Image();image.style.cssText='display:block;margin-left:auto;margin-right:auto';parent.appendChild(image);const done=ready(image);image.src='wide.png';await done;
    assert_approx_equals(image.getBoundingClientRect().x-parent.getBoundingClientRect().x,110,.025);
},'block image auto margins center natural size');
