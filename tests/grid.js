// Aster | Grid through DOM, CSSOM, layout and hit testing | 2026-11-25
// @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
function gridCase(description, container, rules, verify) {
    test(() => {
        const grid = document.createElement('div');
        grid.style.cssText = 'position:absolute;top:0;left:0;display:grid;width:300px;' + container;
        document.body.appendChild(grid);
        try {
            const children = rules.map(rule => {
                const child = document.createElement('div');
                child.style.cssText = rule;
                grid.appendChild(child);
                return child;
            });
            verify(grid, children);
        } finally { grid.remove(); }
    }, description);
}
function box(node) {
    const r = node.getBoundingClientRect();
    return [r.left,r.top,r.width,r.height].map(v => Math.round(v*100)/100);
}
function boxes(nodes, expected) {
    assert_equals(JSON.stringify(nodes.map(box)), JSON.stringify(expected));
}
const cells = 'grid-template-columns:repeat(3,40px);grid-auto-rows:20px;gap:4px';
gridCase('Sparse row placement with two-column spans', cells,
    ['grid-column:span 2','','','grid-column:span 2',''], (g,n) => {
        boxes(n,[[0,0,84,20],[88,0,40,20],[0,24,40,20],[44,24,84,20],[0,48,40,20]]);
        assert_equals(getComputedStyle(g).gridTemplateRows,'20px 20px 20px');
    });
gridCase('Dense placement fills the hole', cells+';grid-auto-flow:row dense',
    ['grid-column:span 2','grid-column:span 2',''], (g,n) => {
        boxes(n,[[0,0,84,20],[0,24,84,20],[88,0,40,20]]);
    });
gridCase('Definite cells reserve space before automatic placement',cells,
    ['','grid-column:1;grid-row:1','grid-column:1 / -1'], (g,n) => {
        boxes(n,[[44,0,40,20],[0,0,40,20],[0,24,128,20]]);
    });
gridCase('Negative and reversed numbered lines',cells,
    ['grid-column:-1 / -3;grid-row:1','grid-row:2;grid-column:2/2'], (g,n) => {
        boxes(n,[[44,0,84,20],[44,24,40,20]]);
    });
gridCase('Auto placement follows order modified document order',cells,
    ['order:2','order:-1','order:2'],(g,n) => boxes(n,[[44,0,40,20],[0,0,40,20],[88,0,40,20]]));
gridCase('Column-major flow transposes rows and columns',
    'grid-template-rows:20px 30px;grid-auto-columns:66px;gap:4px;grid-auto-flow:column',
    ['','',''],(g,n) => boxes(n,[[0,0,66,20],[0,24,66,30],[70,0,66,20]]));
gridCase('Right-to-left track coordinates','direction:rtl;'+cells,
    ['grid-column:span 2',''],(g,n) => boxes(n,[[216,0,84,20],[172,0,40,20]]));
gridCase('Multiword occupied bitsets','grid-template-columns:repeat(70,2px);grid-auto-rows:10px',
    ['grid-column:1 / span 65;grid-row:1','grid-column:span 4','grid-column:span 2'],
    (g,n) => boxes(n,[[0,0,130,10],[130,0,8,10],[0,10,4,10]]));
gridCase('Implicit tracks before the explicit grid cycle backwards',
    'grid-template-columns:40px;grid-auto-columns:11px 13px;grid-auto-rows:10px',
    ['grid-column:-4;grid-row:1','grid-column:1;grid-row:1','grid-column:3;grid-row:1'],(g,n) => {
        boxes(n,[[0,0,11,10],[24,0,40,10],[75,0,13,10]]);
    });
gridCase('Fraction tracks share space after gaps; percentages and font units',
    'width:305px;font-size:10px;grid-template-columns:2em calc(10% - 0.5px) minmax(0,1fr) 2fr;gap:5px;grid-auto-rows:11px',
    ['','','',''],(g,n) => boxes(n,[[0,0,20,11],[25,0,30,11],[60,0,80,11],[145,0,160,11]]));
gridCase('Minmax freezes the oversized minimum before allocating remaining fractions',
    'grid-template-columns:minmax(200px,1fr) 2fr;grid-auto-rows:10px',['',''],
    (g,n) => boxes(n,[[0,0,200,10],[200,0,100,10]]));
gridCase('Horizontal and vertical gaps are independent','grid-template-columns:30px 55px;grid-auto-rows:10px;gap:8px 3px',
    ['','',''],(g,n) => boxes(n,[[0,0,30,10],[33,0,55,10],[0,18,30,10]]));
gridCase('Case-sensitive area names and dot cells',
    'grid-template-areas:"Side ... Header" "Side . Body";grid-template-columns:50px 8px 80px;grid-template-rows:20px 42px',
    ['grid-area:Body','grid-area:Header','grid-area:Side'],(g,n) => {
        boxes(n,[[58,20,80,42],[58,0,80,20],[0,0,50,62]]);
        assert_equals(getComputedStyle(g).gridTemplateAreas,'"Side . Header" "Side . Body"');
        assert_equals(getComputedStyle(n[2]).gridArea,'Side');
    });
gridCase('Implicitly named areas from explicit lines',
    'grid-template-columns:[story-start] 44px 20px [story-end] 10px;grid-template-rows:[story-start] 20px [story-end]',
    ['grid-area:story'],(g,n) => boxes(n,[[0,0,64,20]]));
gridCase('Numbered matching named lines and named span',
    'grid-template-columns:repeat(3,[lane] 20px) [lane];grid-auto-rows:10px',
    ['grid-column:2 lane / span 2 lane'],(g,n) => boxes(n,[[20,0,40,10]]));
gridCase('Justify/align center respect the grid area',
    'grid-template-columns:100px;grid-template-rows:80px;justify-items:center;align-items:center',
    ['width:20px;height:24px'],(g,n)=>boxes(n,[[40,28,20,24]]));
gridCase('Definite track area supplies percentage basis',
    'grid-template-columns:100px;grid-template-rows:80px',['width:50%;height:25%'],
    (g,n)=>boxes(n,[[0,0,50,20]]));
gridCase('Changing a grid declaration forces synchronous coordinate and used-track reads',cells,
    ['',''],(g,n)=>{
        g.style.gridTemplateColumns='70px 90px';
        boxes(n,[[0,0,70,20],[74,0,90,20]]);
        assert_equals(getComputedStyle(g).gridTemplateColumns,'70px 90px');
    });
gridCase('display:contents removes wrapper boxes, preserves inheritance, hit target and event path',cells,[],
    (g)=>{
        const main=document.createElement('main'), inner=document.createElement('section'), a=document.createElement('span');
        g.appendChild(main);main.appendChild(inner);inner.appendChild(a);
        main.style.cssText='display:contents;color:red';inner.style.display='contents';a.style.gridColumn='2';
        assert_equals(main.getClientRects().length,0);
        boxes([a],[[44,0,40,20]]);
        assert_equals(getComputedStyle(a).display,'block');
        assert_equals(getComputedStyle(a).color,'rgb(255, 0, 0)');
        assert_equals(document.elementFromPoint(50,8),a);
        let target=null;main.addEventListener('click',e=>target=e.target);
        a.click();assert_equals(target,a);
        g.style.display='block';assert_equals(getComputedStyle(a).display,'inline');
    });
for(const [value,valid] of [
    ['"a a" "a a"',true],['"a a" "a ."',false],['"a . a"',false],['"a" "b b"',false],
    ['""',false],['" . . "',true],['"正文...侧栏"',true],['"hello!"',false],
    ['repeat(0,20px)',false],['minmax(1fr,40px)',false],['repeat(2,repeat(2,10px))',false],
    ['[Case] 10px [next]',true],['[span] 10px',false],
]) test(()=>assert_equals(CSS.supports(value[0]==='"'?'grid-template-areas':'grid-template-columns',value),valid),'Grid grammar '+value);
gridCase('Stretch respects max-height and remains scrollable',
    'grid-template-columns:90px;grid-template-rows:200px',['max-height:70px;overflow:auto'],
    (g,n)=>boxes(n,[[0,0,90,70]]));
gridCase('Inline grid shrinkwraps the sum of fixed columns',
    'position:static;display:inline-grid;width:auto;grid-template-columns:54px 39px;gap:7px;grid-auto-rows:10px',
    ['',''],(g)=>assert_equals(g.getBoundingClientRect().width,100));
gridCase('More than sixteen named areas retain geometry through validation batches',
    'grid-template-columns:repeat(18,10px);grid-template-rows:20px 20px;grid-template-areas:"a b c d e f g h i j k l m n o p q r" "a b c d e f g h i j k l m n o p q r"',
    ['grid-area:r','grid-area:p'],(g,n)=>boxes(n,[[170,0,10,40],[150,0,10,40]]));

const toolbarTracks='grid-template-columns:1fr 2fr 1fr;grid-auto-rows:20px;';
for(const gap of ['gap','grid-gap']) {
    gridCase('A percentage flex item uses its own fraction track with '+gap,
        toolbarTracks+gap+':10px', ['','','width:100%;display:flex;justify-content:flex-end'], (g,n)=>{
            const button=document.createElement('button');
            button.style.cssText='width:24px;height:10px;margin:0;border:0;padding:0';
            n[2].appendChild(button);
            boxes(n,[[0,0,70,20],[80,0,140,20],[230,0,70,20]]);
            assert_equals(box(button)[0],276);
        });
}
gridCase('Mixed percentage preferred width is resolved after the tracks are known',
    toolbarTracks+'gap:10px',['','','box-sizing:border-box;width:calc(100% - 10px);padding:0 5%'],
    (g,n)=>boxes(n,[[0,0,70,20],[80,0,140,20],[230,0,60,20]]));
gridCase('Definite border-box widths and margins still contribute to fraction minima',
    toolbarTracks+'gap:10px',['','','box-sizing:border-box;width:102px;padding:0 10px;margin-left:10px'],
    (g,n)=>boxes(n,[[0,0,56,20],[66,0,112,20],[198,0,102,20]]));
for(const [track,rule,expected] of [
    ['1fr','min-width:0','80px 80px'],
    ['1fr','overflow:hidden','80px 80px'],
    ['1fr','overflow:clip','40px 120px'],
    ['minmax(min-content,1fr)','min-width:0','40px 120px'],
    ['1fr','min-width:calc(5% + 95px)','65px 95px'],
]) {
    gridCase('Track minimum for '+track+' and '+rule,
        'width:160px;grid-template-columns:1fr '+track,['','width:100%;'+rule],(g,n)=>{
            const fixed=document.createElement('div');fixed.style.width='120px';n[1].appendChild(fixed);
            assert_equals(getComputedStyle(g).gridTemplateColumns,expected);
        });
}
gridCase('Grid gap aliases share declarations, CSSOM accessors and priorities','',[],g=>{
    const s=g.style;
    s.setProperty('grid-gap','3px 9px','important');
    assert_equals(s.getPropertyPriority('gap'),'important');
    assert_equals(s.gridRowGap,'3px');
    assert_equals(s['grid-column-gap'],'9px');
    s.gridColumnGap='6px';
    assert_equals(s.columnGap,'6px');
    assert_equals(s.removeProperty('grid-row-gap'),'3px');
    assert_equals(s.rowGap,'');
    s.gridGap='4px 7px';
    assert_equals(s.getPropertyValue('gap'),'4px 7px');
    assert_equals(getComputedStyle(g).gridColumnGap,'7px');
    assert_true(s.cssText.includes('gap: 4px 7px'));
    assert_false(s.cssText.includes('grid-gap:'));
    assert_true(CSS.supports('GRID-GAP','1rem'));
});

gridCase('Responsive card grid using a custom property in the grid shorthand',
    'width:320px;gap:10px;grid:auto-flow / repeat(var(--cols,3), 1fr)',
    ['height:20px','height:20px','height:20px','height:20px'],(grid,items)=>{
        boxes(items,[[0,0,100,20],[110,0,100,20],[220,0,100,20],[0,30,100,20]]);
        grid.style.setProperty('--cols','2');
        boxes(items,[[0,0,155,20],[165,0,155,20],[0,30,155,20],[165,30,155,20]]);
        assert_equals(document.elementFromPoint(180,35),items[3]);
        assert_equals(getComputedStyle(grid).grid,'20px 20px / 155px 155px / none / row / auto / auto');
        assert_equals(getComputedStyle(grid).gap,'10px');
    });
gridCase('Template shorthand preserves implicit tracks and grid resets them',
    'gap:5px;grid-auto-rows:70px;grid-auto-flow:column dense',[],grid=>{
        const s=grid.style;
        s.gridTemplate='[top] "a a" 20px [bottom] / 40px 60px';
        assert_equals(s.gridTemplateAreas,'"a a"');
        assert_equals(s.gridTemplateRows,'[top] 20px [bottom]');
        assert_equals(s.gridAutoRows,'70px');
        assert_equals(s.gridAutoFlow,'column dense');
        s.gridTemplate='"a a" / auto-flow';
        assert_equals(s.gridTemplateColumns,'40px 60px');
        s.grid='auto-flow dense 30px / 100px';
        assert_equals(s.gridTemplateAreas,'none');
        assert_equals(s.gridAutoRows,'30px');
        assert_equals(s.gridTemplateColumns,'100px');
        assert_equals(s.gap,'5px');
    });
