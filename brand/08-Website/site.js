'use strict'
const $=s=>document.querySelector(s)
const guide=[
 ['look','Read the current room again. Each description ends with the available directions.'],
 ['north, east, south, west','Move to a connected room. The short forms n, e, s and w also work. The causeway connects the watchtower to the east and the shore to the west.'],
 ['take key','Pick up the brass key in the watchtower. Carry it west to the causeway.'],
 ['inventory','Check your pack for the key. You can also type i.'],
 ['unlock gate','Use the key at the causeway. Head north to finish your journey.'],
 ['help','List commands without leaving the room. Use the Restart button to begin again.']
]
const create=(n,c)=>{const el=document.createElement(n);el.textContent=c||'';return el}
guide.forEach(([k,v],i)=>{const d=create('details');d.append(create('summary',k),create('p',v));d.open=i===0;$('#entries').append(d)})
$('#search').oninput=e=>{
 let count=0
 for(const d of document.querySelectorAll('details')){
  d.hidden=!d.textContent.toLowerCase().includes(e.target.value.trim().toLowerCase())
  if(!d.hidden)count++
 }
 $('#nohits').hidden=count!==0
}
const rooms={
 causeway:{name:'The Causeway',desc:'A bell tolls over black water. An iron gate bars the road north. A lamp burns in the watchtower to the east.',dirs:{east:'tower',west:'shore'}},
 tower:{name:'Watchtower',desc:'A cold hearth. A single chair. Through the slit window, the gate looks small enough to hold.',dirs:{west:'causeway'}},
 shore:{name:'The Shore',desc:'A ferryman points across the causeway. “The keeper left the key in the tower.”',dirs:{east:'causeway'}},
 keep:{name:'Wyrmhold',desc:'The bell falls silent. Lanterns flare along the walls as you pass under the arch.',dirs:{south:'causeway'}}
}
let loc,key,open,moves,historyList,pos
function say(s,kind=''){const p=create('p',s);p.className=kind;$('#log').append(p);$('#log').scrollTop=$('#log').scrollHeight}
function exits(){return {...rooms[loc].dirs,...(open&&loc==='causeway'?{north:'keep'}:{})}}
function look(){
 say(rooms[loc].name,'event')
 say(loc==='causeway'&&open?'The gate stands open. Beyond the arch, a path leads north.':rooms[loc].desc)
 if(loc==='tower'&&!key)say('A brass key rests on the mantel.','event')
 if(loc==='keep')say('You reached Wyrmhold. The demo is complete.','good')
 say('Exits   '+Object.keys(exits()).join('   '),'exits')
}
function update(){
 $('#location').textContent=rooms[loc].name
 $('#hasKey').textContent=key?'Brass':'Missing'
 $('#locked').textContent=open?'Open':'Locked'
 $('#moves').textContent=moves
 const list=['look',...Object.keys(exits()),...(loc==='tower'&&!key?['take key']:[]),...(loc==='causeway'&&key&&!open?['unlock gate']:[]),'inventory','help']
 $('#quick').replaceChildren(...list.map(x=>{let b=create('button',x);b.className='chip';b.onclick=()=>run(x);return b}))
}
function run(cmd){
 cmd=cmd.trim().toLowerCase().replace(/\s+/g,' ')
 if(!cmd)return
 historyList.push(cmd);pos=historyList.length
 say('> '+cmd,'prompt')
 const short=new Map([['e','east'],['s','south'],['n','north'],['w','west'],['l','look'],['i','inventory'],['get key','take key'],['open gate','unlock gate']])
 const k=short.get(cmd)||cmd.replace(/^go /,'')
 if(Object.hasOwn(exits(),k)){loc=exits()[k];moves++;look()}
 else if(k==='help')say(guide.map(x=>x[0]).join('  /  '),'exits')
 else if(k==='look')look()
 else if(k==='inventory')say(key?'In your pack   a brass key.':'Your pack is empty.','event')
 else if(k==='north'&&loc==='causeway')say('The gate is locked. Find the brass key.','error')
 else if(k==='take key'){
  if(key)say('You already have the brass key.')
  else if(loc!=='tower')say('There is no key here.','error')
  else{key=true;say('You take the brass key. The causeway lies west.','good')}
 }else if(k==='unlock gate'){
  if(loc!=='causeway')say('The gate is at the causeway.','error')
  else if(!key)say('You need the brass key.','error')
  else{open=true;say('The gate is open. The road leads north.','good')}
 }else say('That does not work here. Type help for a list of commands.','error')
 update()
}
function reset(){loc='causeway';key=open=false;moves=0;historyList=[];pos=0;$('#cmd').value='';$('#log').replaceChildren();look();update()}
$('#reset').onclick=reset
$('#command').onsubmit=e=>{e.preventDefault();run($('#cmd').value);$('#cmd').value='';$('#cmd').focus()}
$('#cmd').onkeydown=e=>{if(e.key==='ArrowUp'||e.key==='ArrowDown'){e.preventDefault();pos=Math.max(0,Math.min(historyList.length,pos+(e.key==='ArrowUp'?-1:1)));e.target.value=historyList[pos]||''}}
function palette(){
 const n=['black','red','green','yellow','blue','magenta','cyan','white']
 for(const [el,ids] of [['baseColors',['bg','ink','red','gold','muted','panel','line','soft','pine','onaccent']],['ansiColors',[...n,...n.map(x=>'bright-'+x)].map(x=>'ansi-'+x)]]){
  const grid=$('#'+el);grid.replaceChildren()
  for(let name of ids){
   let code=getComputedStyle(document.documentElement).getPropertyValue('--nm-'+name).trim()
   let btn=create('button'),box=create('span'),desc=create('div',name.replace('ansi-',''))
   box.style.background=code;desc.append(create('small',code));btn.className='swatch';btn.append(box,desc);grid.append(btn)
   btn.onclick=async()=>{try{await navigator.clipboard.writeText(code);desc.querySelector('small').textContent='Copied';setTimeout(()=>desc.querySelector('small').textContent=code,1100)}catch{window.prompt('Copy the selected hex value',code)}}
  }
 }
}
function applyTheme(id){
 document.documentElement.dataset.theme=id
 $('.theme').setAttribute('aria-label','Use '+(id==='light'?'dark':'light')+' theme')
 $('meta[name="theme-color"]').content=id==='light'?'#FAF6E9':'#1B1D1F'
 if(!document.documentElement.dataset.offline){
 $('link[rel="icon"]').href='icons/favicon-'+id+'.svg'
 $('link[rel="apple-touch-icon"]').href='icons/apple-touch-icon-'+id+'.png'
 const m=$('link[rel="manifest"]')
 if(m&&location.protocol!=='file:')m.href=id+'/site.webmanifest'
 }
 palette()
}
$('.theme').onclick=()=>{let v=document.documentElement.dataset.theme==='dark'?'light':'dark';applyTheme(v);try{localStorage.setItem('nm-theme',v)}catch{}}
function menu(on){$('#nav').classList.toggle('open',on);$('.menu').setAttribute('aria-expanded',String(on))}
$('.menu').onclick=()=>menu(!$('#nav').classList.contains('open'))
function route(){
 let key=location.hash.slice(1)||'home'
 if(key==='content'){$('#content').focus();return}
 if(!['play','guide','style','home'].includes(key))key='lost'
 for(let p of document.querySelectorAll('[data-page]'))p.hidden=p.id!=='page-'+key
 for(let a of document.querySelectorAll('nav a')){if(a.hash==='#'+key)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current')}
 document.title='NextMUD | '+({home:'The gate is open',play:'Terminal',guide:'Field guide',style:'Style guide',lost:'Dead end'})[key]
 menu(false);window.scrollTo(0,0)
 if(key==='play'&&innerWidth>800)$('#cmd').focus({preventScroll:true})
}
window.addEventListener('hashchange',route)
applyTheme(document.documentElement.dataset.theme)
reset()
route()
