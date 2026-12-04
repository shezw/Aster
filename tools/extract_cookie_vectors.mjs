/* Aster | Extract case data from pinned upstream WPT registrations | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {readFileSync, writeFileSync} from 'node:fs';
import {basename, join} from 'node:path';
import {createHash} from 'node:crypto';
import {createContext, runInContext} from 'node:vm';
const [directory, output] = process.argv.slice(2);
const manifest=JSON.parse(readFileSync(new URL('../tests/cookie-vector-sources.json',import.meta.url)));
function source(entry) {
    const bytes=readFileSync(join(directory,basename(entry.path)));
    const sha=createHash('sha1').update('blob '+bytes.length+'\0').update(bytes).digest('hex');
    if(sha!==entry.sha)throw Error('Unexpected upstream blob: '+entry.path);
    return bytes.toString();
}
const cases=[];
for(const entry of manifest.files){
    const sandbox=createContext({});
    runInContext(source(manifest.helper),sandbox);
    for(const kind of ['http','dom']){
        sandbox[kind+'CookieTest']=(cookie,expected,name,defaultPath=true)=>{
            cases.push({source:entry.path,name,kind,inputs:Array.isArray(cookie)?cookie:[cookie],expected,
                        reader:kind==='http' && defaultPath?'/cookies/resources/echo-cookie.html':'/'+entry.path});
        };
    }
    for(const script of source(entry).matchAll(/<script>([\s\S]*?)<\/script>/g))runInContext(script[1],sandbox);
}
writeFileSync(output,JSON.stringify({commit:manifest.commit,cases},null,2)+'\n');
