/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* ECMA-402's observable JS conversions and property descriptors. The hidden
 * handle owns the native ICU formatter; formatting does not re-read options. */
((canonicalTag, matchLocale, currencyDigits, timeZone, createFormatter, formatValue, preferred, localeSettings,
  createCollator, bindCompare, registerCollator, collatorOptions, registerListFormat, formatList, listOptions, registerLocale, localeTag,
  pluralSelect, pluralKeywords, formatRelativeTime) => {
    'use strict';
    const define = Object.defineProperty, create = Object.create;
    const floor = Math.floor, max = Math.max, min = Math.min, now = Date.now;
    const intl = {}, slots = new WeakMap();
    const isInstance=Function.prototype.call.bind(Function.prototype[Symbol.hasInstance]);
    const property = (o, k, v) => define(o, k, { value: v, writable: true, configurable: true });
    const add = (a,...values) => { for (const value of values) define(a,a.length,{value,writable:true,configurable:true,enumerable:true}); };
    const tag = (o, name) => define(o, Symbol.toStringTag, { value: name, configurable: true });
    function localeList(locales) {
        if (locales === undefined) return [];
        if (locales === null) throw new TypeError('Invalid locale list');
        const single = localeTag(locales);
        const list = single !== undefined ? [single] : typeof locales === 'string' ? [locales] : Object(locales);
        const count = min(max(floor(+list.length), 0), 9007199254740991);
        const result = [];
        for (let i = 0; i < count; ++i) {
            if (!(i in list)) continue;
            const value = list[i];
            if (typeof value !== 'string' && (value === null || (typeof value !== 'object' && typeof value !== 'function')))
                throw new TypeError('Expected a locale name');
            const stored = localeTag(value);
            const canonical = stored === undefined ? canonicalTag(`${value}`) : stored;
            let duplicate=false;
            for (let j=0;j<result.length;++j) if (result[j]===canonical) duplicate=true;
            if (!duplicate) define(result,result.length,{value:canonical,writable:true,configurable:true,enumerable:true});
        }
        return result;
    }
    function option(options, name, allowed, fallback) {
        const raw = options[name];
        if (raw === undefined) return fallback;
        const value = `${raw}`;
        if (!allowed.includes(value)) throw new RangeError('Invalid '+name);
        return value;
    }
    function digits(value, low, high, fallback) {
        if (value === undefined) return fallback;
        const v = +value;
        if (!(v >= low && v <= high)) throw new RangeError('Digit option out of range');
        return floor(v);
    }
    const matcher = ['lookup', 'best fit'];
    const base = id => id.replace(/-[a-z0-9]-.*/i, '');
    function supported(locales, options, date) {
        const list = localeList(locales);
        if (options === null) throw new TypeError('Invalid options');
        option(options === undefined ? create(null) : Object(options), 'localeMatcher', matcher, 'best fit');
        return list.filter(id => matchLocale(base(id), date));
    }
    function choose(list, date) {
        for (const id of list) {
            const match = matchLocale(base(id), date);
            if (match) return { id: match, requested: id };
        }
        const match = matchLocale(base(preferred), date) || 'en';
        return { id: match, requested: preferred };
    }
    const unicodeType = value => {
        if (value === undefined) return;
        const type = `${value}`;
        if (!/^[a-z0-9]{3,8}(?:-[a-z0-9]{3,8})*$/i.test(type)) throw new RangeError('Invalid Unicode locale type');
        return type.toLowerCase();
    };
    const note = (out, key, v) => { if (v !== undefined) out[key] = v; };
    function numberConfig(o, out) {
        const style = option(o, 'style', ['decimal','currency','percent','unit'], 'decimal');
        const currencyRaw = o.currency;
        let currency;
        if (currencyRaw !== undefined) {
            currency = `${currencyRaw}`;
            if (!/^[a-z]{3}$/i.test(currency)) throw new RangeError('Invalid currency');
            currency = currency.toUpperCase();
        }
        if (style==='currency' && !currency) throw new TypeError('Missing currency');
        const display = option(o, 'currencyDisplay', ['code','symbol','narrowSymbol','name'], 'symbol');
        const accounting = option(o, 'currencySign', ['standard','accounting'], 'standard');
        const unitRaw = o.unit;
        const unit = unitRaw === undefined ? undefined : `${unitRaw}`;
        const simple = /^(?:acre|bit|byte|celsius|centimeter|day|degree|fahrenheit|fluid-ounce|foot|gallon|gigabit|gigabyte|gram|hectare|hour|inch|kilobit|kilobyte|kilogram|kilometer|liter|megabit|megabyte|meter|microsecond|mile|mile-scandinavian|milliliter|millimeter|millisecond|minute|month|nanosecond|ounce|percent|petabyte|pound|second|stone|terabit|terabyte|week|yard|year)$/;
        if (unit !== undefined && (unit.split('-per-').length > 2 || !unit.split('-per-').every(v => simple.test(v))))
            throw new RangeError('Invalid unit');
        const width = option(o, 'unitDisplay', ['long','short','narrow'], 'short');
        const skeleton = [];
        out.style = style;
        if (style === 'currency') {
            Object.assign(out, {currency, currencyDisplay: display, currencySign: accounting});
            add(skeleton,'currency/'+currency, {code:'unit-width-iso-code',name:'unit-width-full-name',
                symbol:'unit-width-short',narrowSymbol:'unit-width-narrow'}[display]);
        } else if (style === 'unit') {
            if (!unit) throw new TypeError('Missing unit');
            Object.assign(out,{unit,unitDisplay:width});
            add(skeleton,'unit/'+unit, 'unit-width-'+(width === 'long' ? 'full-name' : width));
        } else if (style === 'percent') add(skeleton,'percent', 'scale/100');
        const notation = option(o, 'notation', ['standard','scientific','engineering','compact'], 'standard');
        const intDigits = o.minimumIntegerDigits, minFrac = o.minimumFractionDigits, maxFrac = o.maximumFractionDigits;
        const minSig = o.minimumSignificantDigits, maxSig = o.maximumSignificantDigits;
        const increment = digits(o.roundingIncrement, 1, 5000, 1);
        if (![1,2,5,10,20,25,50,100,200,250,500,1000,2000,2500,5000].includes(increment))
            throw new RangeError('Invalid rounding increment');
        const rounding = option(o, 'roundingMode', ['ceil','floor','expand','trunc','halfCeil','halfFloor','halfExpand','halfTrunc','halfEven'], 'halfExpand');
        const priority = option(o, 'roundingPriority', ['auto','morePrecision','lessPrecision'], 'auto');
        const trailing = option(o, 'trailingZeroDisplay', ['auto','stripIfInteger'], 'auto');
        out.minimumIntegerDigits = digits(intDigits,1,21,1);
        const compactDefault = notation === 'compact' && minFrac === undefined && maxFrac === undefined &&
            minSig === undefined && maxSig === undefined && priority === 'auto';
        const needSig = compactDefault || priority !== 'auto' || minSig !== undefined || maxSig !== undefined;
        const needFrac = compactDefault || priority !== 'auto' || !needSig;
        const defaultMin = style === 'currency' && notation === 'standard' ? currencyDigits(currency) : 0;
        const defaultMax = style === 'percent' ? 0 : style === 'currency' && notation === 'standard' ? defaultMin : 3;
        let fracPattern, sigPattern;
        if (needSig) {
            out.minimumSignificantDigits = digits(minSig,1,21,1);
            out.maximumSignificantDigits = digits(maxSig,out.minimumSignificantDigits,21,compactDefault ? 2 : 21);
            sigPattern = '@'.repeat(out.minimumSignificantDigits)+'#'.repeat(out.maximumSignificantDigits-out.minimumSignificantDigits);
        }
        if (needFrac) {
            let low = digits(minFrac,0,100,undefined), high = digits(maxFrac,0,100,undefined);
            if (low === undefined) low = min(defaultMin,high === undefined ? defaultMin : high);
            if (high === undefined) high = compactDefault ? 0 : max(defaultMax,low);
            if (high < low) throw new RangeError('Fraction digits are reversed');
            out.minimumFractionDigits = low; out.maximumFractionDigits = high;
            fracPattern = high ? '.'+'0'.repeat(low)+'#'.repeat(high-low) : 'precision-integer';
        }
        let precision = needSig && needFrac ? fracPattern+'/'+sigPattern+(priority === 'lessPrecision' ? 's' : 'r')
            : needSig ? sigPattern : fracPattern;
        if (increment !== 1) {
            if (needSig) throw new TypeError('Rounding increment requires fraction digits');
            if (out.minimumFractionDigits !== out.maximumFractionDigits) throw new RangeError('Unequal fraction digits');
            let decimal = String(increment).padStart(out.minimumFractionDigits+1, '0');
            if (out.minimumFractionDigits) decimal=decimal.slice(0,-out.minimumFractionDigits)+'.'+decimal.slice(-out.minimumFractionDigits);
            precision = 'precision-increment/'+decimal;
        }
        add(skeleton,precision+(trailing === 'stripIfInteger' ? '/w' : ''),'integer-width/+'+'0'.repeat(out.minimumIntegerDigits));
        add(skeleton,'rounding-mode-'+({ceil:'ceiling',floor:'floor',expand:'up',trunc:'down',halfCeil:'half-ceiling',
            halfFloor:'half-floor',halfExpand:'half-up',halfTrunc:'half-down',halfEven:'half-even'}[rounding]));
        const compact = option(o, 'compactDisplay', ['short','long'], 'short');
        const group = o.useGrouping;
        const groupDefault = notation === 'compact' ? 'min2' : 'auto';
        let grouping;
        if (group === undefined) grouping=groupDefault;
        else if (group === true) grouping='always';
        else if (!group) grouping=false;
        else {
            grouping=`${group}`;
            if (grouping === 'true' || grouping === 'false') grouping=groupDefault;
            if (!['always','auto','min2'].includes(grouping)) throw new RangeError('Invalid grouping');
        }
        add(skeleton,!grouping ? 'group-off' : grouping === 'always' ? 'group-on-aligned' : 'group-'+grouping);
        const sign = option(o,'signDisplay',['auto','never','always','exceptZero','negative'],'auto');
        let signKey = sign === 'exceptZero' ? 'except-zero' : sign;
        if (style === 'currency' && accounting === 'accounting' && sign !== 'never')
            signKey = sign === 'auto' ? 'accounting' : 'accounting-'+signKey;
        add(skeleton,'sign-'+signKey);
        if (notation === 'compact') add(skeleton,'compact-'+compact);
        else if (notation !== 'standard') add(skeleton,notation);
        Object.assign(out,{useGrouping:grouping,notation});
        if (notation === 'compact') out.compactDisplay=compact;
        Object.assign(out,{signDisplay:sign,roundingIncrement:increment,roundingMode:rounding,
            roundingPriority:compactDefault ? 'morePrecision' : priority,trailingZeroDisplay:trailing});
        return skeleton.join(' ');
    }
    const dateFields = {
        weekday:['E','narrow','short','long'], era:['G','narrow','short','long'],
        year:['y','numeric','2-digit'], month:['M','numeric','2-digit','narrow','short','long'],
        day:['d','numeric','2-digit'], dayPeriod:['B','narrow','short','long'],
        hour:['j','numeric','2-digit'], minute:['m','numeric','2-digit'], second:['s','numeric','2-digit'],
        fractionalSecondDigits:['S'], timeZoneName:['z','short','long','shortOffset','longOffset','shortGeneric','longGeneric']
    };
    const styles = ['full','long','medium','short'];
    function dateConfig(o, out, hc, required, defaults) {
        const skeleton = [];
        for (const [key, [letter, ...values]] of Object.entries(dateFields)) {
            if (key === 'fractionalSecondDigits') {
                const v = digits(o[key],1,3,undefined);
                if (v !== undefined) { out[key]=v; add(skeleton,'S'.repeat(v)); }
                continue;
            }
            const v = option(o,key,values,undefined);
            if (!v) continue;
            out[key]=v;
            if (key === 'timeZoneName') add(skeleton,{short:'z',long:'zzzz',shortOffset:'O',longOffset:'OOOO',shortGeneric:'v',longGeneric:'vvvv'}[v]);
            else {
                const count={numeric:1,'2-digit':2,short:3,long:4,narrow:5}[v];
                add(skeleton,(key==='hour' ? ({h11:'K',h12:'h',h23:'H',h24:'k'}[hc] || 'j') : letter).repeat(count));
            }
        }
        option(o,'formatMatcher',['basic','best fit'],'best fit');
        const ds=option(o,'dateStyle',styles,undefined), ts=option(o,'timeStyle',styles,undefined);
        if (ds || ts) {
            if (skeleton.length) throw new TypeError('Cannot mix date/time styles and component fields');
            if ((required==='date' && ts) || (required==='time' && ds)) throw new TypeError('Incompatible date/time style');
            note(out,'dateStyle',ds); note(out,'timeStyle',ts);
        } else {
            const hasDate=['weekday','year','month','day'].some(key=>key in out);
            const hasTime=['dayPeriod','hour','minute','second','fractionalSecondDigits'].some(key=>key in out);
            if (!(required!=='time' && hasDate || required!=='date' && hasTime)) {
                if (defaults!=='time') {
                    Object.assign(out,{year:'numeric',month:'numeric',day:'numeric'});
                    add(skeleton,'yMd');
                }
                if (defaults!=='date') {
                    Object.assign(out,{hour:'numeric',minute:'numeric',second:'numeric'});
                    add(skeleton,({h11:'K',h12:'h',h23:'H',h24:'k'}[hc] || 'j')+'ms');
                }
            }
        }
        return [skeleton.join(''),styles.indexOf(ds),styles.indexOf(ts)];
    }
    let dateRecord;
    const legacy=Symbol('IntlLegacyConstructedSymbol');
    function register(date) {
        const name = date ? 'DateTimeFormat' : 'NumberFormat';
        function initialize(locales,raw,required,defaults) {
            const list=localeList(locales);
            if (raw===null) throw new TypeError('Invalid options');
            const o=raw===undefined ? create(null) : Object(raw);
            option(o,'localeMatcher',matcher,'best fit');
            const choice=choose(list,date);
            const ca=date ? unicodeType(o.calendar) : undefined, nu=unicodeType(o.numberingSystem);
            const raw12=date ? o.hour12 : undefined;
            const hour12=raw12===undefined ? undefined : !!raw12;
            const cycles=['h11','h12','h23','h24'];
            const hc=date ? option(o,'hourCycle',cycles,undefined) : undefined;
            const resolvedLocale=localeSettings(choice.id,choice.requested,date,ca,nu,hour12,hc);
            const out=create(null);
            out.locale=resolvedLocale.locale;
            if (date) out.calendar=resolvedLocale.calendar;
            out.numberingSystem=resolvedLocale.numberingSystem;
            let handle;
            if (date) {
                const rawZone=o.timeZone;
                out.timeZone=timeZone(rawZone===undefined ? undefined : `${rawZone}`);
                const [spec,ds,ts]=dateConfig(o,out,resolvedLocale.hourCycle,required,defaults);
                handle=createFormatter(true,resolvedLocale.icu,spec,out.timeZone,ds,ts);
                if ('hour' in out || ts>=0) {
                    out.hourCycle=resolvedLocale.hourCycle;
                    out.hour12=['h11','h12'].includes(out.hourCycle);
                }
            } else handle=createFormatter(false,resolvedLocale.icu,numberConfig(o,out));
            return {date,handle,out,bound:undefined};
        }
        if (date) dateRecord=initialize;
        function Constructor() {
            const record=initialize(arguments[0],arguments[1],'any','date');
            const obj=new.target ? this : create(Constructor.prototype);
            slots.set(obj,record);
            if (!new.target && isInstance(Constructor,this)) {
                define(this,legacy,{value:obj});
                return this;
            }
            return obj;
        }
        define(Constructor,'name',{value:name,configurable:true});
        const proto=Constructor.prototype;
        tag(proto,'Intl.'+name);
        function slot(self,unwrap=false) {
            let value=slots.get(self);
            if (!value && unwrap && isInstance(Constructor,self)) value=slots.get(self[legacy]);
            if (!value || value.date!==date) throw new TypeError('Invalid Intl receiver');
            return value;
        }
        function input(value) {
            if (date) return value===undefined ? now() : +value;
            if (typeof value==='object' && value!==null || typeof value==='function') {
                const primitive=value[Symbol.toPrimitive];
                if (primitive!==undefined && primitive!==null) {
                    value=primitive.call(value,'number');
                    if (Object(value)===value) throw new TypeError('Expected a primitive');
                } else {
                    let v=value, converted=false;
                    for (const key of ['valueOf','toString']) {
                        const method=v[key];
                        if (typeof method!=='function') continue;
                        const candidate=method.call(v);
                        if (Object(candidate)!==candidate) { value=candidate; converted=true; break; }
                    }
                    if (!converted) throw new TypeError('Expected a primitive');
                }
            }
            if (typeof value==='bigint') return value;
            if (typeof value==='string') {
                const clean=value.trim();
                if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(clean)) return clean;
                if (/^0[xob]/i.test(clean)) { try { return BigInt(clean); } catch {} }
            }
            return +value;
        }
        const formatGetter=Object.getOwnPropertyDescriptor({get format(){
            const record=slot(this,true);
            if (!record.bound) record.bound=(value)=>formatValue(record.handle,input(value));
            return record.bound;
        }},'format').get;
        define(proto,'format',{get:formatGetter,configurable:true});
        property(proto,'formatToParts',({formatToParts(value){
            const record=slot(this);
            return formatValue(record.handle,input(value),true,record.out.style==='unit');
        }}).formatToParts);
        const order=date ? ['locale','calendar','numberingSystem','timeZone','hourCycle','hour12',...Object.keys(dateFields),'dateStyle','timeStyle'] :
            ['locale','numberingSystem','style','currency','currencyDisplay','currencySign','unit','unitDisplay','minimumIntegerDigits',
             'minimumFractionDigits','maximumFractionDigits','minimumSignificantDigits','maximumSignificantDigits','useGrouping','notation',
             'compactDisplay','signDisplay','roundingIncrement','roundingMode','roundingPriority','trailingZeroDisplay'];
        property(proto,'resolvedOptions',({resolvedOptions(){
            const out=slot(this,true).out, result={};
            for (const k of order) if (k in out) define(result,k,{value:out[k],writable:true,enumerable:true,configurable:true});
            return result;
        }}).resolvedOptions);
        property(Constructor,'supportedLocalesOf',({supportedLocalesOf(locales){return supported(locales,arguments[1],date);}}).supportedLocalesOf);
        define(Constructor,'prototype',{writable:false});
        property(intl,name,Constructor);
    }
    register(false); register(true);

    const collatorProto = {};
    function initCollator(locales, raw) {
        const list = localeList(locales);
        if (raw === null) throw new TypeError('Invalid Collator options');
        const o = raw === undefined ? create(null) : Object(raw);
        const usage = option(o,'usage',['sort','search'],'sort');
        option(o,'localeMatcher',matcher,'best fit');
        const co = unicodeType(o.collation);
        const kn = o.numeric;
        const kf = option(o,'caseFirst',['upper','lower','false'],undefined);
        const choice = choose(list,2);
        const sensitivity = option(o,'sensitivity',['base','accent','case','variant'],undefined);
        const ignore = o.ignorePunctuation;
        return createCollator(choice.id,choice.requested,usage,co,kn === undefined ? undefined : !!kn,
                              kf,sensitivity,ignore === undefined ? undefined : !!ignore);
    }
    const Collator = registerCollator(initCollator,collatorProto);
    const compareGetter = Object.getOwnPropertyDescriptor({get compare() {
        return bindCompare(this);
    }},'compare').get;
    define(collatorProto,'compare',{get:compareGetter,configurable:true});
    property(collatorProto,'resolvedOptions',({resolvedOptions() {
        return {...collatorOptions(this)};
    }}).resolvedOptions);
    property(Collator,'supportedLocalesOf',({supportedLocalesOf(locales) {
        return supported(locales,arguments[1],2);
    }}).supportedLocalesOf);
    tag(collatorProto,'Intl.Collator');
    property(intl,'Collator',Collator);

    const listTypes = ['conjunction','disjunction','unit'], listStyles = ['long','short','narrow'];
    function initListFormat(locales, options) {
        const list = localeList(locales);
        if (options === undefined) options = create(null);
        else if (!options || (typeof options !== 'object' && typeof options !== 'function'))
            throw new TypeError('Invalid ListFormat options');
        option(options,'localeMatcher',matcher,'best fit');
        const locale = choose(list,3).id;
        const type = option(options,'type',listTypes,'conjunction');
        const style = option(options,'style',listStyles,'long');
        return [locale,listTypes.indexOf(type),listStyles.indexOf(style)];
    }
    function stringList(iterable) {
        const list = [];
        if (iterable !== undefined) for (const value of iterable) {
            if (typeof value !== 'string') throw new TypeError('Expected a list of strings');
            define(list,list.length,{value,writable:true,enumerable:true,configurable:true});
        }
        return list;
    }
    const listProto = {};
    const ListFormat = registerListFormat(initListFormat,listProto);
    property(listProto,'format',({format(list) { return formatList(this,list,stringList,false); }}).format);
    property(listProto,'formatToParts',({formatToParts(list) { return formatList(this,list,stringList,true); }}).formatToParts);
    property(listProto,'resolvedOptions',({resolvedOptions() { return listOptions(this); }}).resolvedOptions);
    property(ListFormat,'supportedLocalesOf',({supportedLocalesOf(locales) {
        return supported(locales,arguments[1],3);
    }}).supportedLocalesOf);
    tag(listProto,'Intl.ListFormat');
    property(intl,'ListFormat',ListFormat);
    let defaultCompare;
    property(String.prototype,'localeCompare',({localeCompare(other) {
        if (this == null) throw new TypeError('Missing localeCompare receiver');
        const left = `${this}`, right = `${other}`;
        const locales = arguments[1], options = arguments[2];
        if (locales === undefined && options === undefined) {
            if (!defaultCompare) defaultCompare = bindCompare(new Collator());
            return defaultCompare(left,right);
        }
        return bindCompare(new Collator(locales,options))(left,right);
    }}).localeCompare);
    const segmenterSlots = new WeakMap(), segmentsSlots = new WeakMap(), segIterSlots = new WeakMap();
    const isExtChar = cp =>
        (cp >= 0x0300 && cp <= 0x036f) || (cp >= 0x1ab0 && cp <= 0x1aff) ||
        (cp >= 0x1dc0 && cp <= 0x1dff) || (cp >= 0x20d0 && cp <= 0x20ff) ||
        (cp >= 0xfe00 && cp <= 0xfe0f) || (cp >= 0xfe20 && cp <= 0xfe2f) ||
        (cp >= 0x1f3fb && cp <= 0x1f3ff) || (cp >= 0xe0100 && cp <= 0xe01ef) ||
        cp === 0x200c || cp === 0x20e3;
    const isRI = cp => cp >= 0x1f1e6 && cp <= 0x1f1ff;
    const isWordChar = ch => /[\p{L}\p{N}_]/u.test(ch);
    const isSentEnd = ch => ch === '.' || ch === '!' || ch === '?' || ch === '\u3002' || ch === '\uff01' || ch === '\uff1f' || ch === '\u2026';
    function nextGraphemeEnd(str, start) {
        const len = str.length;
        if (start >= len) return len;
        if (str.charCodeAt(start) === 0x0d && start + 1 < len && str.charCodeAt(start + 1) === 0x0a) return start + 2;
        let i = start;
        let cp = str.codePointAt(i);
        i += cp > 0xffff ? 2 : 1;
        if (isRI(cp) && i < len) {
            const cp2 = str.codePointAt(i);
            if (isRI(cp2)) i += cp2 > 0xffff ? 2 : 1;
        }
        while (i < len) {
            const next = str.codePointAt(i);
            if (next === 0x200d) {
                i += 1;
                if (i < len) {
                    const after = str.codePointAt(i);
                    i += after > 0xffff ? 2 : 1;
                }
                continue;
            }
            if (isExtChar(next)) {
                i += next > 0xffff ? 2 : 1;
                continue;
            }
            break;
        }
        return i;
    }
    function nextSegment(str, granularity, start) {
        const len = str.length;
        if (start >= len) return null;
        if (granularity === 'grapheme') {
            const end = nextGraphemeEnd(str, start);
            return { segment: str.slice(start, end), index: start, input: str, end };
        }
        if (granularity === 'word') {
            const gEnd = nextGraphemeEnd(str, start);
            const first = str.slice(start, gEnd);
            if (isWordChar(first)) {
                let end = gEnd;
                while (end < len) {
                    const nEnd = nextGraphemeEnd(str, end);
                    const ch = str.slice(end, nEnd);
                    if (isWordChar(ch)) { end = nEnd; continue; }
                    if ((ch === "'" || ch === '\u2019') && nEnd < len) {
                        const aEnd = nextGraphemeEnd(str, nEnd);
                        if (isWordChar(str.slice(nEnd, aEnd))) { end = aEnd; continue; }
                    }
                    break;
                }
                return { segment: str.slice(start, end), index: start, input: str, isWordLike: true, end };
            }
            if (/^\s$/u.test(first)) {
                let end = gEnd;
                while (end < len) {
                    const nEnd = nextGraphemeEnd(str, end);
                    if (/^\s$/u.test(str.slice(end, nEnd))) end = nEnd;
                    else break;
                }
                return { segment: str.slice(start, end), index: start, input: str, isWordLike: false, end };
            }
            return { segment: first, index: start, input: str, isWordLike: false, end: gEnd };
        }
        let end = start;
        while (end < len) {
            const nEnd = nextGraphemeEnd(str, end);
            const ch = str.slice(end, nEnd);
            end = nEnd;
            if (isSentEnd(ch)) {
                while (end < len && /["')\]\u201d\u2019\u300d\u300f]/.test(str[end])) ++end;
                while (end < len && (str[end] === ' ' || str[end] === '\t')) ++end;
                break;
            }
            if (ch === '\n' || ch === '\r\n') break;
        }
        return { segment: str.slice(start, end), index: start, input: str, end };
    }
    const segIterProto = create(Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]())));
    property(segIterProto, 'next', ({next() {
        const st = segIterSlots.get(this);
        if (!st) throw new TypeError('Invalid SegmentIterator receiver');
        if (st.pos >= st.input.length) return { value: undefined, done: true };
        const seg = nextSegment(st.input, st.granularity, st.pos);
        if (!seg) return { value: undefined, done: true };
        st.pos = seg.end;
        const out = st.granularity === 'word'
            ? { segment: seg.segment, index: seg.index, input: seg.input, isWordLike: seg.isWordLike }
            : { segment: seg.segment, index: seg.index, input: seg.input };
        return { value: out, done: false };
    }}).next);
    tag(segIterProto, 'Segmenter String Iterator');
    const segmentsProto = {};
    property(segmentsProto, 'containing', ({containing(index) {
        const st = segmentsSlots.get(this);
        if (!st) throw new TypeError('Invalid Segments receiver');
        const n = index === undefined ? 0 : +index;
        const idx = Number.isNaN(n) ? 0 : (n === 0 || !Number.isFinite(n) ? n : (n < 0 ? -floor(-n) : floor(n)));
        if (idx < 0 || idx >= st.input.length) return undefined;
        let pos = 0;
        while (pos < st.input.length) {
            const seg = nextSegment(st.input, st.granularity, pos);
            if (!seg) return undefined;
            if (idx >= seg.index && idx < seg.end) {
                return st.granularity === 'word'
                    ? { segment: seg.segment, index: seg.index, input: seg.input, isWordLike: seg.isWordLike }
                    : { segment: seg.segment, index: seg.index, input: seg.input };
            }
            pos = seg.end;
        }
        return undefined;
    }}).containing);
    define(segmentsProto, Symbol.iterator, { value() {
        const st = segmentsSlots.get(this);
        if (!st) throw new TypeError('Invalid Segments receiver');
        const iter = create(segIterProto);
        segIterSlots.set(iter, { input: st.input, granularity: st.granularity, pos: 0 });
        return iter;
    }, writable: true, configurable: true });
    function Segmenter(locales, options) {
        if (!new.target) throw new TypeError('Intl.Segmenter requires new');
        const list = localeList(locales);
        if (options === null) throw new TypeError('Invalid options');
        const o = options === undefined ? create(null) : Object(options);
        option(o, 'localeMatcher', matcher, 'best fit');
        const granularity = option(o, 'granularity', ['grapheme', 'word', 'sentence'], 'grapheme');
        const resolved = choose(list, 0);
        segmenterSlots.set(this, { locale: resolved.id, granularity });
    }
    const segProto = Segmenter.prototype;
    property(segProto, 'segment', ({segment(input) {
        const st = segmenterSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.Segmenter receiver');
        const segs = create(segmentsProto);
        segmentsSlots.set(segs, { input: `${input}`, granularity: st.granularity });
        return segs;
    }}).segment);
    property(segProto, 'resolvedOptions', ({resolvedOptions() {
        const st = segmenterSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.Segmenter receiver');
        return { locale: st.locale, granularity: st.granularity };
    }}).resolvedOptions);
    property(Segmenter, 'supportedLocalesOf', ({supportedLocalesOf(locales) {
        return supported(locales, arguments[1], 0);
    }}).supportedLocalesOf);
    tag(segProto, 'Intl.Segmenter');
    property(intl, 'Segmenter', Segmenter);

    const pluralSlots = new WeakMap();
    function PluralRules(locales, options) {
        if (!new.target) throw new TypeError('Intl.PluralRules requires new');
        const list = localeList(locales);
        if (options === null) throw new TypeError('Invalid options');
        const o = options === undefined ? create(null) : Object(options);
        option(o, 'localeMatcher', matcher, 'best fit');
        const type = option(o, 'type', ['cardinal', 'ordinal'], 'cardinal');
        const minInt = digits(o.minimumIntegerDigits, 1, 21, 1);
        const minFrac = o.minimumFractionDigits === undefined ? 0 : digits(o.minimumFractionDigits, 0, 20, 0);
        const maxFrac = o.maximumFractionDigits === undefined ? max(minFrac, 3) : digits(o.maximumFractionDigits, minFrac, 20, 3);
        const resolved = choose(list, 0);
        pluralSlots.set(this, {
            locale: resolved.id, type,
            minimumIntegerDigits: minInt,
            minimumFractionDigits: minFrac,
            maximumFractionDigits: maxFrac
        });
    }
    property(PluralRules.prototype, 'select', ({select(value) {
        const st = pluralSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.PluralRules receiver');
        return pluralSelect(st.locale, st.type === 'ordinal', +value);
    }}).select);
    property(PluralRules.prototype, 'resolvedOptions', ({resolvedOptions() {
        const st = pluralSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.PluralRules receiver');
        return {
            locale: st.locale, type: st.type,
            minimumIntegerDigits: st.minimumIntegerDigits,
            minimumFractionDigits: st.minimumFractionDigits,
            maximumFractionDigits: st.maximumFractionDigits,
            pluralCategories: pluralKeywords(st.locale, st.type === 'ordinal')
        };
    }}).resolvedOptions);
    property(PluralRules, 'supportedLocalesOf', ({supportedLocalesOf(locales) {
        return supported(locales, arguments[1], 0);
    }}).supportedLocalesOf);
    tag(PluralRules.prototype, 'Intl.PluralRules');
    property(intl, 'PluralRules', PluralRules);

    const relSlots = new WeakMap();
    const relStyles = ['long', 'short', 'narrow'];
    const relUnits = {
        year: 0, years: 0, quarter: 1, quarters: 1, month: 2, months: 2,
        week: 3, weeks: 3, day: 4, days: 4, hour: 5, hours: 5,
        minute: 6, minutes: 6, second: 7, seconds: 7
    };
    const relSingular = ['year', 'quarter', 'month', 'week', 'day', 'hour', 'minute', 'second'];
    function RelativeTimeFormat(locales, options) {
        if (!new.target) throw new TypeError('Intl.RelativeTimeFormat requires new');
        const list = localeList(locales);
        if (options === null) throw new TypeError('Invalid options');
        const o = options === undefined ? create(null) : Object(options);
        option(o, 'localeMatcher', matcher, 'best fit');
        const style = option(o, 'style', relStyles, 'long');
        const numeric = option(o, 'numeric', ['always', 'auto'], 'always');
        const resolved = choose(list, 0);
        relSlots.set(this, { locale: resolved.id, style, numeric, styleId: relStyles.indexOf(style) });
    }
    property(RelativeTimeFormat.prototype, 'format', ({format(value, unit) {
        const st = relSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.RelativeTimeFormat receiver');
        const n = +value;
        if (!Number.isFinite(n)) throw new RangeError('Value must be finite');
        const u = `${unit}`;
        if (!Object.hasOwn(relUnits, u)) throw new RangeError('Invalid unit: ' + u);
        return formatRelativeTime(st.locale, st.styleId, st.numeric === 'auto' ? 1 : 0, n, relUnits[u]);
    }}).format);
    property(RelativeTimeFormat.prototype, 'formatToParts', ({formatToParts(value, unit) {
        const st = relSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.RelativeTimeFormat receiver');
        const n = +value;
        if (!Number.isFinite(n)) throw new RangeError('Value must be finite');
        const u = `${unit}`;
        if (!Object.hasOwn(relUnits, u)) throw new RangeError('Invalid unit: ' + u);
        const text = formatRelativeTime(st.locale, st.styleId, st.numeric === 'auto' ? 1 : 0, n, relUnits[u]);
        const unitName = relSingular[relUnits[u]];
        const m = /\d+/.exec(text);
        if (!m) return [{ type: 'literal', value: text }];
        const parts = [];
        if (m.index > 0) parts.push({ type: 'literal', value: text.slice(0, m.index) });
        parts.push({ type: 'integer', value: m[0], unit: unitName });
        if (m.index + m[0].length < text.length) parts.push({ type: 'literal', value: text.slice(m.index + m[0].length) });
        return parts;
    }}).formatToParts);
    property(RelativeTimeFormat.prototype, 'resolvedOptions', ({resolvedOptions() {
        const st = relSlots.get(this);
        if (!st) throw new TypeError('Invalid Intl.RelativeTimeFormat receiver');
        return { locale: st.locale, style: st.style, numeric: st.numeric, numberingSystem: 'latn' };
    }}).resolvedOptions);
    property(RelativeTimeFormat, 'supportedLocalesOf', ({supportedLocalesOf(locales) {
        return supported(locales, arguments[1], 0);
    }}).supportedLocalesOf);
    tag(RelativeTimeFormat.prototype, 'Intl.RelativeTimeFormat');
    property(intl, 'RelativeTimeFormat', RelativeTimeFormat);

    property(intl,'Locale',registerLocale());
    property(intl,'getCanonicalLocales',({getCanonicalLocales(locales){return localeList(locales);}}).getCanonicalLocales);
    const NF=intl.NumberFormat;
    const numberValue=Function.prototype.call.bind(Number.prototype.valueOf);
    const bigintValue=Function.prototype.call.bind(BigInt.prototype.valueOf);
    const dateValue=Function.prototype.call.bind(Date.prototype.getTime);
    property(Number.prototype,'toLocaleString',({toLocaleString(){
        const value=numberValue(this), formatter=new NF(arguments[0],arguments[1]);
        return formatValue(slots.get(formatter).handle,value);
    }}).toLocaleString);
    property(BigInt.prototype,'toLocaleString',({toLocaleString(){
        const value=bigintValue(this), formatter=new NF(arguments[0],arguments[1]);
        return formatValue(slots.get(formatter).handle,value);
    }}).toLocaleString);
    for (const name of ['toLocaleString','toLocaleDateString','toLocaleTimeString']) {
        const onlyDate=name==='toLocaleDateString', onlyTime=name==='toLocaleTimeString';
        property(Date.prototype,name,({[name](){
            const t=dateValue(this);
            if (Number.isNaN(t)) return 'Invalid Date';
            const required=onlyDate?'date':onlyTime?'time':'any';
            const record=dateRecord(arguments[0],arguments[1],required,required==='any'?'all':required);
            return formatValue(record.handle,t);
        }})[name]);
    }
    tag(intl,'Intl');
    property(globalThis,'Intl',intl);
})
