'use strict';
let token = '', online = false, pending = false, state = null;
const $ = (id) => document.getElementById(id);
const notice = (message, error=false) => { $('notice').textContent=message; $('notice').classList.toggle('error',error); };
const format = (n, digits=1) => n == null ? '—' : Number(n).toFixed(digits);
function lockControls() {
  document.querySelectorAll('button, input, select').forEach(el => { el.disabled = !online || pending || !!state?.job.running; });
}
async function request(path, data) {
  pending=true; lockControls();
  try {
    const response=await fetch(path,{method:'POST',headers:{'Content-Type':'application/json','X-Lab-Token':token},body:JSON.stringify(data)});
    const body=await response.json();
    if(!response.ok) throw new Error(body.message || body.error || 'Request failed');
    notice(path==='/api/job' ? 'Run started. Watch the journal for each result.' : `Request accepted · ${format(body.ms,2)} ms`);
  } catch(error) { notice(error.message,true); }
  finally { pending=false; lockControls(); await poll(); }
}
function draw(samples) {
  for(const [key,id,max] of [['mhz','frequency-line',1500],['mv','voltage-line',1000]]) {
    const points=samples.map((s,i)=>[48+(samples.length<=1 ? 0 : i/(samples.length-1)*622),190-Math.min(1,s[key]/max)*165]);
    const d=points.map(([x,y],i)=>`${i?'L':'M'}${x.toFixed(1)},${y.toFixed(1)}`).join(' ');
    $(id).setAttribute('d',points.length===1 ? `${d} L670,${points[0][1]}` : d);
  }
}
function render(data) {
  const previousJob=state?.job;
  state=data; token=data.token; online=data.connection.connected;
  if(previousJob?.running && !data.job.running) notice(`${data.job.kind} finished · ${data.job.completed} requests · ${data.job.errors} errors`,data.job.errors>0);
  $('connection').textContent=online?'● Controller connected':'○ Controller unavailable';
  $('backend').textContent=data.backend.name;
  document.querySelector('#fault-input option[value="4"]').textContent=data.backend.kind==='fpga' ? 'Suppress IRQ (UART still polls status)' : 'Drop software IRQ → fallback';
  const r=data.registers;
  if(r) {
    $('pstate').textContent=`P${r.pstate}`;
    $('state-description').textContent=['Highest performance','Balanced performance','Efficient operation','Safe fallback'][r.pstate];
    $('mhz').textContent=r.mhz; $('mv').textContent=r.mv; $('temp').textContent=format(r.temp_mc/1000);
    $('status-label').textContent=(r.status&4)?'FAULT / SAFE STATE':(r.status&1)?'BUSY':'READY';
    $('completed').textContent=r.transitions; $('timeouts').textContent=r.timeouts;
    $('sequence').textContent=`SEQUENCE ${r.sequence}`;
    $('bench-hint').textContent=(r.limit_w<200 || r.temp_mc>=85000 || r.fault!==0) ? 'Current limits or faults can reject benchmark requests. Use Recover to safe state for a clean run.' : 'Ready for a clean run: 250 W is the default recovery budget. Errors are reported, not hidden.';
    for(const button of document.querySelectorAll('[data-state]')) {
      const selected=Number(button.dataset.state)===r.pstate;
      button.classList.toggle('selected',selected); button.setAttribute('aria-pressed',String(selected));
    }
    for(const [id,value] of [['limit-input',r.limit_w],['temp-input',r.temp_mc/1000],['fault-input',r.fault]]) {
      const el=$(id);
      if(document.activeElement!==el && !el.dataset.dirty) el.value=value;
    }
  } else {
    for(const id of ['pstate','mhz','mv','temp']) $(id).textContent='—';
    notice(data.connection.error,true);
  }
  $('latency').textContent=format(data.latency.p95_ms,2);
  const h=data.host;
  $('host-platform').textContent=`${h.model || h.os} / ${h.architecture}`;
  $('host-cpu').textContent=`${h.cores ?? '—'} cores / ${h.memory_gib == null ? 'unavailable' : h.memory_gib+' GiB'}`;
  $('host-load').textContent=h.load.map(n=>format(n,2)).join(' / ');
  $('board-state').textContent=data.backend.kind==='fpga' ? 'USB UART backend selected. Registers execute in FPGA logic. Voltage and temperature remain modeled.' : 'Emulator mode. No serial port is opened and no board is programmed.';
  const j=data.job;
  $('job-status').textContent=j.kind?`${j.running?'Running':'Finished'} ${j.kind} · ${j.completed}/${j.total} requests · ${j.errors} errors${j.message?' · '+j.message:''}`:'Ready for a run';
  if(data.events.length) {
    $('event-rows').replaceChildren(...data.events.slice(0,30).map(e=>{
      const tr=document.createElement('tr');
      const values=[new Date(e.time*1000).toLocaleTimeString(),e.action,e.value,e.error?e.message:'Accepted',`${format(e.ms,2)} ms`];
      values.forEach((text,i)=>{const td=document.createElement('td');td.textContent=text;if(i===3)td.className=e.error?'bad':'ok';tr.append(td);});
      return tr;
    }));
  }
  draw(data.samples); lockControls();
}
let polling=false, initialized=false;
async function poll() {
  if(polling) return;
  polling=true;
  try {
    const response=await fetch('/api/state',{cache:'no-store'});
    if(!response.ok) throw new Error('Local server is unavailable');
    render(await response.json());
    if(!initialized) {notice(state.backend.kind==='fpga' ? 'FPGA register transport selected. Electrical values remain modeled; host information is read-only.' : 'Native execution on your Mac. Controller readings are modeled; host information is read-only.');initialized=true;}
  } catch(error) { online=false; $('connection').textContent='○ Connection lost';notice(error.message+'. Restart the dashboard server to reconnect.',true);lockControls(); }
  finally {polling=false;}
}
document.querySelectorAll('[data-state]').forEach(el=>el.addEventListener('click',()=>request('/api/control',{action:'pstate',value:Number(el.dataset.state)})));
document.querySelectorAll('[data-job]').forEach(el=>el.addEventListener('click',()=>request('/api/job',{kind:el.dataset.job})));
document.querySelectorAll('form[data-action]').forEach(form=>{
  const input=form.querySelector('input, select');
  input.addEventListener('input',()=>{input.dataset.dirty='1';});
  form.addEventListener('submit',e=>{
    e.preventDefault();
    const action=form.dataset.action;
    const value=Number(input.value)*(action==='temperature'?1000:1);
    delete input.dataset.dirty;
    request('/api/control',{action,value});
  });
});
document.querySelectorAll('nav a').forEach(a=>a.addEventListener('click',()=>{document.querySelectorAll('nav a').forEach(x=>x.classList.remove('active'));a.classList.add('active');}));
lockControls(); poll(); setInterval(poll,650);
