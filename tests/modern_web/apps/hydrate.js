/* Aster | Server and client rendering of the same search form | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function SearchForm(){
  const h=React.createElement;
  const [saved,save]=React.useState('');
  return h(React.Fragment,null,h('h1',null,'Station search'),
    h('p',{id:'summary',className:saved?'ok':''},saved?'Station: '+saved:'Enter a station'),
    h('form',{onReset:()=>save(''),onSubmit:e=>{e.preventDefault();save(new FormData(e.currentTarget).get('station'))}},
      h('div',{className:'actions'},h('input',{name:'station',defaultValue:'',autoComplete:'off'}),
      h('button',{type:'submit'},'Find station'),h('button',{type:'reset'},'Clear'))));
}
if(typeof document!=='undefined'){
  const mount=document.getElementById('mount'), original=mount.querySelector('input');
  original.addEventListener('input',()=>{
    const typed=original.value;
    setTimeout(()=>{
      ReactDOM.hydrateRoot(mount,React.createElement(SearchForm),{onRecoverableError:e=>console.error(String(e))});
      requestAnimationFrame(()=>console.log('HYDRATION '+JSON.stringify({typed,same:original===mount.querySelector('input'),value:mount.querySelector('input').value})));
    },80);
  },{once:true});
}
