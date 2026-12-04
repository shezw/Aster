/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const imageTick=()=>new Promise(resolve=>setTimeout(resolve,20));
const imageEvent=image=>new Promise((resolve,reject)=>{const timer=setTimeout(()=>reject(Error('image event timeout: '+image.complete+' '+image.naturalWidth)),1500);image.onload=image.onerror=e=>{clearTimeout(timer);resolve(e);};});
const imagePath=url=>url.slice(url.lastIndexOf('/')+1);
const bootTrace=[];
document.addEventListener('DOMContentLoaded',()=>bootTrace.push('dom'));
document.getElementById('initial').onload=()=>bootTrace.push('image');
document.getElementById('initial').src='wide.png?boot';
const bootLoaded=new Promise(resolve=>window.addEventListener('load',()=>{bootTrace.push('window');resolve();}));
promise_test(async()=>{
    await bootLoaded;assert_equals(bootTrace.at(-1),'window');assert_true(bootTrace.includes('image'));assert_true(bootTrace.includes('dom'));
    assert_equals(document.readyState,'complete');
},'document load waits for local image completion');
test(()=>{
    const image=new Image(32,16);assert_true(image instanceof HTMLImageElement);assert_true(image instanceof HTMLElement);
    assert_equals(Image.prototype,HTMLImageElement.prototype);assert_equals(image.width,32);assert_equals(image.height,16);
    assert_true(image.complete);assert_equals(image.naturalWidth,0);assert_equals(image.currentSrc,'');
    image.alt='中文';assert_equals(image.getAttribute('alt'),'中文');
},'Image constructor and reflected attributes');
test(()=>assert_class_string(new Image(),'HTMLImageElement'),'HTMLImageElement class identity');
promise_test(async()=>{
    const image=new Image(),events=[];image.onload=e=>events.push(e.type);image.onerror=e=>events.push(e.type);
    image.src='pixels.png';image.src='missing.png';image.src='wide.png';assert_equals(events.length,0);
    await imageTick();assert_array_equals(events,['load']);assert_true(image.complete);assert_equals(image.naturalWidth,80);assert_equals(image.naturalHeight,40);
    assert_equals(imagePath(image.currentSrc),'wide.png');
},'successive src mutations select only the latest local image');
promise_test(async()=>{
    const image=new Image(),event=imageEvent(image);image.src='pixels.png';const e=await event;
    assert_equals(e.type,'load');assert_true(e.isTrusted);assert_false(e.bubbles);assert_false(e.cancelable);assert_false(e.composed);
    assert_equals(image.width,2);assert_equals(image.height,2);
},'trusted non-bubbling image load and intrinsic dimensions');
promise_test(async()=>{
    const image=new Image(),first=imageEvent(image);image.src='wide.png';await first;
    const event=imageEvent(image);image.src='invalid.png';await event;
    assert_true(image.complete);assert_equals(image.naturalWidth,0);assert_equals(image.naturalHeight,0);assert_equals(imagePath(image.currentSrc),'invalid.png');
},'broken replacement clears old natural dimensions');
promise_test(async()=>{
    const image=new Image(),event=imageEvent(image);image.src='truncated.png';assert_equals((await event).type,'error');assert_true(image.complete);assert_equals(image.naturalWidth,0);
},'truncated PNG reports an asynchronous error');
promise_test(async()=>{
    const image=new Image(),first=imageEvent(image);image.src='pixels.png';await first;
    const event=imageEvent(image);image.src='';assert_true(image.complete);assert_equals((await event).type,'error');assert_equals(image.currentSrc,'');assert_equals(image.naturalWidth,0);
},'empty src clears pixels and dispatches error');
promise_test(async()=>{
    const image=new Image(),first=imageEvent(image);image.src='pixels.png';await first;
    const events=[];image.onload=e=>events.push(e.type);image.onerror=e=>events.push(e.type);image.removeAttribute('src');await imageTick();
    assert_array_equals(events,[]);assert_true(image.complete);assert_equals(image.currentSrc,'');assert_equals(image.naturalWidth,0);
},'removing src clears pixels without error');
promise_test(async()=>{
    const first=new Image(),ready=imageEvent(first);first.src='wide.png';await ready;
    const second=new Image(),done=imageEvent(second);second.src='wide.png';assert_true(second.complete);assert_equals(second.naturalWidth,80);await done;
    assert_equals(imagePath(second.currentSrc),'wide.png');
},'available image cache switches natural dimensions synchronously');
promise_test(async()=>{
    const inert=document.implementation.createHTMLDocument(),image=inert.createElement('img');image.src='pixels.png';await imageTick();
    assert_true(image.complete);assert_equals(image.naturalWidth,0);const ready=imageEvent(image);document.adoptNode(image);await ready;
    assert_true(image.complete);assert_equals(image.naturalWidth,2);
},'inert document image activates after adoption');
promise_test(async()=>{
    const image=new Image(),events=[];let done;
    const finished=new Promise(resolve=>done=resolve);image.onload=()=>{events.push(image.naturalWidth);if(events.length===1)image.src='wide.png';else done();};
    image.src='pixels.png';await finished;assert_array_equals(events,[2,80]);
},'load handler can replace the current source');
