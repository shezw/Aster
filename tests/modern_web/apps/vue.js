/* Aster | Vue result filter and native modal | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const {h,ref,computed,createApp}=Vue;
createApp({setup(){
  const filtered=ref(false), panel=ref(null), selected=ref('');
  const jobs=[{name:'Build 41',done:true},{name:'Build 42',done:false},{name:'Build 43',done:false}];
  const shown=computed(()=>jobs.filter(job=>!filtered.value||!job.done));
  function detail(job){selected.value=job.name;panel.value.showModal()}
  return ()=>[h('h1','Build queue'),
    h('p',{id:'summary',class:filtered.value?'ok':''},filtered.value?'2 active builds':'3 builds'),
    h('div',{class:'actions'},[h('button',{onClick:()=>filtered.value=!filtered.value},filtered.value?'Show all':'Active only')]),
    h('div',{class:'rows'},shown.value.map(job=>h('button',{key:job.name,class:'row',onClick:()=>detail(job)},job.name))),
    h('dialog',{ref:panel},[h('p',{id:'detail'},selected.value),h('button',{onClick:()=>panel.value.close()},'Close')])];
}}).mount('#mount');
