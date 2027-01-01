// What the JavaScript engine in Windows (Chakra) lacks of what pulsrweb and three.js use.
(function(G){
  function def(o,n,f){ if(!o[n]) Object.defineProperty(o,n,{value:f,writable:true,configurable:true}); }
  def(Object,'fromEntries',function(it){var o={};for(var e of it)o[e[0]]=e[1];return o;});
  def(Array.prototype,'flat',function(d){d=d===undefined?1:d;var r=[];this.forEach(function(x){if(Array.isArray(x)&&d>0)r.push.apply(r,x.flat(d-1));else r.push(x);});return r;});
  def(Array.prototype,'flatMap',function(f,t){return this.map(f,t).flat();});
  function at(i){i=Math.trunc(i)||0;return this[i<0?this.length+i:i];}
  def(Array.prototype,'at',at); def(String.prototype,'at',at); def(Object.getPrototypeOf(Float32Array.prototype),'at',at);
  function fl(f){for(var i=this.length-1;i>=0;i--)if(f(this[i],i,this))return this[i];}
  function fi(f){for(var i=this.length-1;i>=0;i--)if(f(this[i],i,this))return i;return -1;}
  def(Array.prototype,'findLast',fl); def(Array.prototype,'findLastIndex',fi);
  def(Array.prototype,'toSorted',function(f){return this.slice().sort(f);});
  def(Array.prototype,'toReversed',function(){return this.slice().reverse();});
  def(String.prototype,'replaceAll',function(a,b){return this.split(a).join(b);});
  def(Object,'hasOwn',function(o,k){return Object.prototype.hasOwnProperty.call(o,k);});
  if (!G.BigUint64Array) { G.BigUint64Array = class {}; G.BigInt64Array = class {}; }
  if (!G.FinalizationRegistry) G.FinalizationRegistry = class { register() {} unregister() {} };
  if (!G.WeakRef) G.WeakRef = class { constructor(to) { this.to = to; } deref() { return this.to; } };
  if (!G.AbortController) G.AbortController = class { constructor() { this.signal = { aborted: false, addEventListener() {}, removeEventListener() {} }; } abort() {} };
  def(String.prototype, 'trimEnd', String.prototype.trimRight);
  def(String.prototype, 'trimStart', String.prototype.trimLeft);
  def(String.prototype, 'matchAll', function (r) { var all = [], m, c = new RegExp(r.source, r.flags); while ((m = c.exec(this))) { all.push(m); if (!m[0]) c.lastIndex++; } return all[Symbol.iterator](); });
  if (!G.BigInt) G.BigInt = Number;
})(globalThis);

