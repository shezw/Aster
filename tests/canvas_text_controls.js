/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const c=document.createElement('canvas'),g=c.getContext('2d');g.font='24px Test';const result={errors:[],cases:[],metrics:[]};
 const check=(value,name)=>{if(!value)result.errors.push(name);};
 const inputs=['AB','A B','A\u2028B','A\u2029B','A\vB','A\0B','A\u0085B','A\u200bB','A\u00adB','A\ud800B','A\ufffdB'];
 for(const text of inputs){const m=g.measureText(text);result.metrics.push({text,width:m.width,ascent:m.actualBoundingBoxAscent,descent:m.actualBoundingBoxDescent});}
 const m=result.metrics;
 for(const index of [2,3,4])check(m[index].width===m[1].width,'separator becomes one space '+index);
 for(const index of [5,7,8])check(m[index].width===m[0].width,'zero-width control '+index);
 check(m[6].descent<10,'NEL created a second line');check(m[9].width===m[10].width,'one replacement per lone surrogate');
 /* Normalization must not mutate the source or feed author-supplied intrinsic
  * replacements back into a native binding. */
 const original=String.prototype.toWellFormed;try{String.prototype.toWellFormed=()=>{throw Error('author callback');};check(g.measureText('A\ud800B').width===m[10].width,'replaced intrinsic');}finally{String.prototype.toWellFormed=original;}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
