/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const parser = new DOMParser();
const config = parser.parseFromString(
    '<devices xmlns="urn:aster:example"><device id="sensor"><name>温度传感器</name><value>23.5</value></device></devices>',
    'application/xml');
if (config.documentElement.localName === 'parsererror') throw Error('Invalid configuration');
config.querySelector('value').textContent = '24.0';
const snapshot = document.implementation.createDocument('urn:aster:example', 'snapshot');
snapshot.documentElement.append(snapshot.importNode(config.documentElement.firstChild, true));
const encoded = new XMLSerializer().serializeToString(snapshot);
const restored = parser.parseFromString(encoded, 'application/xml');
if (restored.querySelector('value').textContent !== '24.0') throw Error('XML roundtrip failed');
document.getElementById('output').textContent = encoded;
console.log(encoded);
