const {Miniflare,convertV4MiniflareOptions} = require('miniflare');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const site = 'https://shmupdev.com';
const folder = __dirname;
const config = JSON.parse(fs.readFileSync(folder+'/wrangler.jsonc'));
const previous = '<!doctype html><html><head><title>Community poll · TheShmupDev</title></head><body><header class="mast"><a class="site-name">TheShmupDev</a><nav><a href="/">News</a><a href="/poll">Vote</a><a href="/games/terra-diver">Terra Diver</a></nav></header><main><h1>News</h1><article id="next-recomp">Vote for the next shmup recomp</article><article id="terra-diver-rankings">Terra Diver scores and replays are online</article><section id="vote"><button name="choice" value="armed-police-batrider" aria-pressed="false">Armed Police Batrider</button><p>1 total vote</p></section></main></body></html>';
const mf = new Miniflare(convertV4MiniflareOptions({
  modulesRoot: folder+'/..',
  modules:[{type:'ESModule',path:folder+'/worker.js',contents:fs.readFileSync(folder+'/worker.js','utf8')},{type:'Text',path:folder+'/poll.client.txt',contents:fs.readFileSync(folder+'/poll.client.txt','utf8')},
    ...['terra-diver-rank-hud.png','terra-diver-logo.png'].map(file=>({type:'Data',path:folder+'/../assets/'+file,contents:fs.readFileSync(folder+'/../assets/'+file)})),
    ...['../terra-diver-heading.html','../style.css','../home-ethos.html','../terra-diver-guide.html','../terra-diver-how-to-play.html','../features.html','../assets/rank-hud.css','../terra-diver-release.html','../assets/terra-diver-release.css'].map(file=>({type:'Text',path:require('node:path').resolve(folder,file),contents:fs.readFileSync(folder+'/'+file,'utf8')}))],
  compatibilityDate:'2026-11-01',durableObjects:{BALLOTS:{className:'BallotBox',useSQLite:true}},
  bindings:{...config.vars,TURNSTILE_SECRET:'local'},
  outboundService:async req=>{
    if (new URL(req.url).pathname === '/downloads/terra-diver-updates.txt') return new Response('0.4.5\n');
    if(req.url.startsWith('https://challenges.cloudflare.com/')){
      const token=(await req.formData()).get('response');
      return Response.json({success:token!=='invalid',hostname:token==='wrong-host'?'other.example':'shmupdev.com',action:token==='other-action'?'other':'community_poll'});
    }
    if (new URL(req.url).pathname === '/games/terra-diver-enhanced-edition') return new Response(null, {status:404});
    if (new URL(req.url).pathname === '/games/terra-diver') {
      const sections = ['rankings','setup','faq','features','how-to-play'].map(id => `<section id="${id}">Old ${id}</section>`).join('');
      const sample = '<section><h2 class="bar">Sample replay</h2><div><a href="/sample.tdr">Download replay</a></div></section>';
      return new Response(previous.replace('</main>', sections + sample + '</main>'), {headers:{'Content-Type':'text/html'}});
    }
    const html=req.headers.get('Cookie')?.includes('__Host-shmup-ballot=') ? previous.replace('value="armed-police-batrider" aria-pressed="false"','value="armed-police-batrider" aria-pressed="true"'): previous;
    return new Response(html,{headers:{'Content-Type':'text/html','Content-Security-Policy':"default-src 'none'; script-src 'self'"}});
  }
}));
async function submit(choice,proof,cookie='',confirm=false) {
  const body=new URLSearchParams({choice,proof}).toString();
  return mf.dispatchFetch(site+'/polls/after-mars-matrix/vote'+(confirm?'/confirm':''),{method:'POST',headers:{Origin:site,Cookie:cookie,'Content-Type':'application/x-www-form-urlencoded','Content-Length':String(body.length)},body,redirect:'manual'});
}
(async()=>{
 try{
   const css = await mf.dispatchFetch(site+'/style.css');
   assert.match(css.headers.get('Content-Type'), /text\/css/);
   assert((await css.text()).includes('color-scheme: light'));
   for (const archive of ['/downloads/Terra-Diver-Enhanced-Edition.zip','/downloads/Terra-Diver-Playtest-Kit.zip']) {
    for (const method of ['GET','HEAD']) {
     const redirected = await mf.dispatchFetch(site+archive,{method,redirect:'manual'});
     assert.equal(redirected.status,307);
     assert.equal(redirected.headers.get('location'),'https://shmupdev.com/downloads/v0.4.5/Terra-Diver-Enhanced-Edition.zip');
    }
   }
   for(const route of ['/','/poll','/?preview=1']){
     const r=await mf.dispatchFetch(site+route);const html=await r.text();
     assert(html.includes(route === '/poll' ? '<title>Community poll · ShmupDev</title>' : '<title>ShmupDev</title>'));
     assert(html.includes('class="site-name">ShmupDev</a>') && !html.includes('>TheShmupDev</a>'));
     assert(html.includes('<a href="/">Home</a>') && !html.includes('<a href="/poll">Vote</a>'));
     if (route !== '/poll') assert(!html.includes('id="next-recomp"') && html.includes('id="terra-diver-release"') && html.includes('src="/assets/arcade-replay.webp"') && !html.includes('id="terra-diver-rankings"'));
     assert(html.includes('Just show me results') && !html.includes('total vote'));
     assert(!r.headers.has('Set-Cookie') && r.headers.get('Content-Security-Policy').includes('frame-src https://challenges.cloudflare.com'));
   }
   const gameTitle='Terra Diver Enhanced Edition';
   const oldUrl = site+'/games/terra-diver?edition=stv';
   const newUrl = site+'/games/terra-diver-enhanced-edition?edition=stv';
   const moved = await mf.dispatchFetch(oldUrl, {redirect:'manual'});
   assert.equal(moved.status,308);
   assert.equal(moved.headers.get('Location'),newUrl);
   const gamePage=await (await mf.dispatchFetch(newUrl)).text();
   for (const fragment of [`<title>${gameTitle}</title>`, fs.readFileSync(folder+'/../terra-diver-heading.html','utf8').trim(), `<a href="/games/terra-diver-enhanced-edition">${gameTitle}</a>`]) {
     assert(gamePage.includes(fragment));
   }
   for (const id of ['setup','faq','features','how-to-play']) {
     assert.equal(gamePage.split('id="'+id+'"').length, 2);
     assert(!gamePage.includes('Old '+id));
   }
   assert(gamePage.includes('Old rankings'));
   assert(!gamePage.includes('Sample replay') && !gamePage.includes('/sample.tdr'));
   assert(gamePage.includes('<strong>Download</strong>') && gamePage.includes('Include PS1 fourth ship') && gamePage.includes('SLPS-01172'));
   for(const proof of ['','invalid','wrong-host','other-action']) assert.equal((await submit('results',proof)).status,403);
   const get=await submit('results','r1');assert(!get.headers.has('Set-Cookie'));assert((await get.text()).includes('1 total vote'));
   const legacy='__Host-shmup-ballot='+'1'.repeat(32)+'.'+'a'.repeat(64);
   assert((await (await submit('giga-wing','migrate',legacy)).text()).includes('1 total vote'));
   const first=await submit('border-down','v1');assert.equal(first.status,307);
   const cookie=first.headers.get('Set-Cookie').split(';')[0];
   assert.equal((await submit('border-down','v1','',true)).status,403);
   assert((await (await submit('border-down','v1',cookie,true)).text()).includes('2 total votes'));
   assert.equal((await submit('battle-garegga','v1',cookie)).status,403);
   assert((await (await submit('giga-wing','edit',cookie)).text()).includes('2 total votes'));
   const concurrency=await Promise.all([submit('results','race'),submit('results','race')]);
   assert.deepEqual(concurrency.map(r=>r.status).sort(),[200,403]);
   const re=await submit('results','r2',cookie);
   const html=await re.text(); assert(html.includes('Giga Wing · Your vote</th><td>2') && html.includes('2 total votes'));
   console.log('PASS: home, private results, cookie-free viewing, denied tokens, replay and concurrent reuse, first votes, vote edits and legacy vote migration.');
 }finally{await mf.dispose()}
})().catch(e=>{console.error(e);process.exitCode=1});
