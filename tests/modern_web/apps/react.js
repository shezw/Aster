/* Aster | React album list and history route | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const h=React.createElement;
const names=Array.from({length:200},(_,i)=>'Album '+String(i+1).padStart(3,'0'));
function Library(){
  const route=()=>Number(location.hash.slice(1))||0;
  const [album,select]=React.useState(route);
  const list=React.useRef(null), offset=React.useRef(0);
  React.useLayoutEffect(()=>{if(list.current)list.current.scrollTop=offset.current},[album]);
  React.useEffect(()=>{
    const sync=()=>select(route());
    window.addEventListener('popstate',sync);
    return ()=>window.removeEventListener('popstate',sync);
  },[]);
  function open(index){offset.current=list.current.scrollTop;history.pushState({index},'','#'+index);select(index)}
  return h(React.Fragment,null,h('h1',null,'Album library'),
    h('p',{id:'summary',className:album?'ok':''},album?'Playing '+names[album-1]:'200 albums'),
    album?h('button',{onClick:()=>history.back()},'Back to albums'):
      h('div',{className:'rows',id:'rows',ref:list},names.map((name,i)=>h('button',{key:name,className:'row',onClick:()=>open(i+1)},name))));
}
ReactDOM.createRoot(document.getElementById('mount')).render(h(Library));
