/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const fontParent=document.createElement('div'),fontChild=document.createElement('span');
document.body.appendChild(fontParent);fontParent.appendChild(fontChild);
fontParent.style.cssText='font-size:16px;font-family:Test';
for (const [value,specified,computed] of [
    ['16px Test','16px Test','16px Test'],
    ['400 16px Test','400 16px Test','16px Test'],
    ['normal normal 16px/normal serif','16px serif','16px serif'],
    ['italic bold 18px/1.5 "A B", serif','italic bold 18px / 1.5 "A B", serif','italic 700 18px / 27px "A B", serif'],
    ['oblique 16px/24px Test','oblique 16px / 24px Test','oblique 16px / 24px Test'],
    ['bold 125% Test','bold 125% Test','700 20px Test'],
    ['16px/1.2em Arial, sans-serif','16px / 1.2em Arial, sans-serif','16px / 19.2px Arial, sans-serif']
]) test(()=>{
    fontChild.style.cssText='';fontChild.style.font=value;
    assert_equals(fontChild.style.font,specified);
    assert_equals(getComputedStyle(fontChild).font,computed);
},'font shorthand '+value);
test(()=>{
    fontChild.style.font='bold 20px/2 Test';fontChild.style.font='italic 14px/';
    assert_equals(fontChild.style.fontWeight,'bold');
    fontChild.style.font='12px serif';
    assert_equals(fontChild.style.fontWeight,'normal');assert_equals(fontChild.style.lineHeight,'normal');
    assert_equals(fontChild.style.cssText,'font: 12px serif;');
    assert_equals(fontChild.style.removeProperty('font'),'12px serif');assert_equals(fontChild.style.cssText,'');
},'invalid assignment, implicit reset, declaration serialization and removal');
test(()=>{
    fontParent.style.font='16px/2 Test';
    fontChild.style.cssText='font:inherit;font-size:10px';
    assert_equals(getComputedStyle(fontChild).lineHeight,'20px');
    fontChild.style.cssText='--body-font:italic 12px/1.5 Test;font:var(--body-font) !important';
    assert_equals(fontChild.style.getPropertyPriority('font'),'important');
    assert_equals(getComputedStyle(fontChild).font,'italic 12px / 18px Test');
},'inheritance of unitless line height and variable expansion');
