const {Miniflare,convertV4MiniflareOptions} = require('miniflare');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const site = 'https://shmupdev.com';
const folder = __dirname;
const prefix = 'Terra-Diver-Enhanced-Edition';
const installers = ['-Windows-x64.exe', '-Mac-Apple-Silicon.dmg', '-Linux-x64.deb', '-Linux-x64.tar.gz'].map(suffix => prefix + suffix);
let manifestVersion = '0.4.29';
const config = JSON.parse(fs.readFileSync(folder+'/wrangler.jsonc'));
const previous = '<!doctype html><html><head><title>Community poll · TheShmupDev</title></head><body><header class="mast"><a class="site-name">TheShmupDev</a><nav><a href="/">News</a><a href="/poll">Vote</a><a href="/games/terra-diver">Terra Diver</a></nav></header><main><h1>News</h1><article id="next-recomp">Vote for the next shmup recomp</article><article id="terra-diver-rankings">Terra Diver scores and replays are online</article><section id="vote"><button name="choice" value="armed-police-batrider" aria-pressed="false">Armed Police Batrider</button><p>1 total vote</p></section></main><footer><nav></nav></footer></body></html>';
const mf = new Miniflare(convertV4MiniflareOptions({
  modulesRoot: folder+'/..',
  modules:[...['worker.js', 'search.js'].map(file => ({type:'ESModule',path:folder+'/'+file,contents:fs.readFileSync(folder+'/'+file,'utf8')})),{type:'Text',path:folder+'/poll.client.txt',contents:fs.readFileSync(folder+'/poll.client.txt','utf8')},
    ...['terra-diver-rank-hud.png','terra-diver-logo.png'].map(file=>({type:'Data',path:folder+'/../assets/'+file,contents:fs.readFileSync(folder+'/../assets/'+file)})),
    ...['../terra-diver-heading.html','../style.css','../home-ethos.html','../terra-diver-guide.html','../terra-diver-ja.html','../terra-diver-download.html','../assets/terra-diver-download.js','../terra-diver-how-to-play.html','../features.html','../privacy.html','../assets/rank-hud.css','../assets/leaderboard-options.css','../terra-diver-release.html','../assets/terra-diver-release.css'].map(file=>({type:'Text',path:require('node:path').resolve(folder,file),contents:fs.readFileSync(folder+'/'+file,'utf8')}))],
  compatibilityDate:'2026-11-01',durableObjects:{BALLOTS:{className:'BallotBox',useSQLite:true}},
  bindings:{...config.vars,TURNSTILE_SECRET:'local'},
  outboundService:async req=>{
    if (new URL(req.url).pathname.startsWith('/downloads/v0.4.29/')) return new Response(null, {status: new URL(req.url).search === '?published=1' ? 200 : 404});
    if (new URL(req.url).pathname === '/downloads/terra-diver-updates.txt') return new Response(manifestVersion + '\n');
    if(req.url.startsWith('https://challenges.cloudflare.com/')){
      const token=(await req.formData()).get('response');
      return Response.json({success:token!=='invalid',hostname:token==='wrong-host'?'other.example':'shmupdev.com',action:token==='other-action'?'other':'community_poll'});
    }
    const route = new URL(req.url).pathname;
    const htmlResponse = html => new Response(html, {headers: {'Content-Type': 'text/html'}});
    if (route.startsWith('/pilots/')) return htmlResponse(previous.replace('<h1>News</h1>', '<h1>Test Pilot</h1>'));
    if (route.startsWith('/r/')) {
      const summary = route.endsWith('1') ? '<p><a>Test Pilot</a> · 2,137,490 points · Shiden · Difficulty 4</p>' :
        route.endsWith('2') ? '<p>Test Pilot · 300 points · <strong>Unverified</strong></p><p>Checking playback. Refresh this page for the result.</p>' : '';
      return htmlResponse(previous.replace('</main>', '<div class="panel"><p>Enhanced Edition · 5m 42s</p>' + summary + '</div></main>'));
    }
    if (new URL(req.url).pathname === '/games/terra-diver-enhanced-edition') return new Response(null, {status:404});
    if (new URL(req.url).pathname === '/games/terra-diver') {
      const sections = ['rankings','setup','faq','features','how-to-play'].map(id => `<section id="${id}">Old ${id}${id === 'rankings' ? '<div class="score-table-scroll"><table><tbody><tr><td class="stage">6</td><td class="points">24,<wbr>330,<wbr>760</td></tr></tbody></table></div>' : ''}</section>`).join('');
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
   const versioned = await mf.dispatchFetch(site+'/downloads/v0.4.29/Terra-Diver-Enhanced-Edition.zip');
   assert.equal(versioned.status,200);
   for (const v of ['0.4.2','0.4.3','0.4.28']) {
     for (const method of ['GET','HEAD']) {
       const removed = await mf.dispatchFetch(site+'/downloads/v'+v+'/Terra-Diver-Enhanced-Edition.zip?published=1', {method});
       assert.equal(removed.status,410);
       assert.equal(removed.headers.get('cache-control'),'no-store');
     }
   }
   const ja = await mf.dispatchFetch(site+'/ja/terra-diver/');
   assert.equal(ja.headers.get('content-language'), 'ja');
   const jaPage = await ja.text();
   for (const phrase of ['lang="ja"', '蒼穹紅蓮隊', 'T-10616G', 'shmuplations.com/raizing/', 'hreflang="en"', 'English guide',
       '音が途切れる・画面がカクつくとき', 'ゲーム内の言語は変わりません。', 'どちらか一方', 'BIOSのZIPを選ぶ', 'アーケードゲームのZIPを選ぶ', 'サターン版のディスクフォルダーを選ぶ', 'Terra Diver を起動', 'PlayStation版のディスクを選ぶ', 'ボムの得点修正', '/games/terra-diver-enhanced-edition#troubleshooting']) {
     assert(jaPage.includes(phrase), phrase);
   }

   for (const file of [...installers, prefix + '.zip', 'Terra-Diver-Playtest-Kit.zip']) {
     const target = file.endsWith('.zip') ? prefix + '.zip' : file;
     for (const method of ['GET', 'HEAD']) {
       const response = await mf.dispatchFetch(site+'/downloads/'+file, {method, redirect:'manual'});
       assert.equal(response.status, 307);
       assert.equal(response.headers.get('location'), site+'/downloads/v0.4.29/'+target);
       assert.equal(response.headers.get('cache-control'), 'no-store');
       assert.equal((await mf.dispatchFetch(response.headers.get('location'), {method})).status, 200);
     }
   }
   manifestVersion = 'unavailable';
   assert.equal((await mf.dispatchFetch(site+'/downloads/'+installers[0])).status, 503);
   manifestVersion = '0.4.29';
   for(const route of ['/','/poll','/?preview=1']){
     const r=await mf.dispatchFetch(site+route);const html=await r.text();
     assert(html.includes(route === '/poll' ? '<title>Vote for the next arcade shmup after Mars Matrix | ShmupDev</title>' : '<title>ShmupDev | Native arcade shmups for PC</title>'));
     assert(html.includes('class="site-name">ShmupDev</a>') && !html.includes('>TheShmupDev</a>'));
     assert(html.includes('<a href="/">Home</a>') && !html.includes('<a href="/poll">Vote</a>'));
     if (route !== '/poll') assert(!html.includes('id="next-recomp"') && html.includes('id="terra-diver-release"') && html.includes('This is an unofficial fan project') && !html.includes('id="terra-diver-rankings"'));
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
   for (const fragment of [`<title>${gameTitle} – Download and setup | ShmupDev</title>`, fs.readFileSync(folder+'/../terra-diver-heading.html','utf8').trim(), `<a href="/games/terra-diver-enhanced-edition">${gameTitle}</a>`]) {
     assert(gamePage.includes(fragment));
   }
   for (const id of ['setup','faq','features','how-to-play']) {
     assert.equal(gamePage.split('id="'+id+'"').length, 2);
     assert(!gamePage.includes('Old '+id));
   }
   assert.equal(gamePage.split('id="troubleshooting"').length, 2);
   for (const phrase of ['href="#troubleshooting"', 'Graphics → Renderer → OpenGL', 'Graphics → Output resolution → 1920x1080',
       'Lottes Lite', 'under <strong>Language</strong>', 'OpenGL</strong> can both run CRT filters on the GPU', 'Next Extend', 'monitor resolution and refresh rate', '/releases/latest']) {
     assert(gamePage.includes(phrase), phrase);
   }
   assert(!gamePage.includes('SDL_RENDER_DRIVER'));
   const homepage = await (await mf.dispatchFetch(site+'/')).text();
   for (const page of [homepage, gamePage]) {
     assert.equal(page.split('class="platform-download"').length, 2);
     for (const file of installers) assert(page.includes('href="'+site+'/downloads/'+file+'" download'));
     assert(!page.includes('/downloads/'+prefix+'.zip'));
   }
   const leaderboardCss = await mf.dispatchFetch(site+'/assets/leaderboard-options.css?v=8');
   const leaderStyles = await leaderboardCss.text();
   assert.match(leaderStyles, /td\.points \{ white-space: nowrap/);
   assert.match(leaderStyles, /\.board-pilot \{[^}]*white-space: nowrap/);
   assert.match(leaderStyles, /#rankings \.stage \{ display: none/);
   assert.match(leaderStyles, /\.stage-mobile \{ display: block/);
   assert.match(leaderStyles, /max-width: 100%; overflow-x: auto/);
   const detector = await mf.dispatchFetch(site+'/assets/terra-diver-download.js');
   assert.match(detector.headers.get('content-type'), /javascript/);
   assert.equal(await detector.text(), fs.readFileSync(folder+'/../assets/terra-diver-download.js', 'utf8'));
   assert(gamePage.includes('Old rankings'));
   assert(gamePage.includes('<td class="stage">6</td><td class="points">24,<wbr>330,<wbr>760<small class="stage-mobile">Stage 6</small>'));
   assert(!gamePage.includes('Sample replay') && !gamePage.includes('/sample.tdr'));
   assert(gamePage.includes('Unofficial fan project by ShmupDev') && gamePage.includes('日本語ガイド') && gamePage.includes('Capture: ShmupDev'));
   assert(['Choose BIOS ZIP', 'Choose Arcade Game ZIP', 'Choose Saturn disc folder',
           'Choose PlayStation disc', 'Launch Terra Diver (Arcade)', 'Launch Terra Diver (Saturn)',
           'Bomb scoring fixes'].every(text => gamePage.includes('<strong>'+text+'</strong>')));
   assert(!gamePage.includes('Auto-download game files') && gamePage.includes('SLPS-01172'));
   assert(gamePage.includes('<kbd>F10</kbd>') && gamePage.includes('gold enemies, cyan player shots and pink enemy shots'));
   const sitemap = await (await mf.dispatchFetch(site+'/sitemap.xml')).text();
   assert(!sitemap.includes('/pilot') && !sitemap.includes('/r/'));
   for (const match of sitemap.matchAll(/<loc>([^<]+)<\/loc>/g)) {
     const html = await (await mf.dispatchFetch(match[1])).text();
     assert(html.includes('rel="canonical" href="' + match[1] + '"'));
     assert(html.includes('name="description"') && html.includes('content="max-image-preview:large"'));
     assert.equal(html.match(/property="og:image"/g)?.length, 1);
     assert(html.includes('content="summary_large_image"') && html.includes('href="/favicon-96.png"'));
     const image = new URL(html.match(/property="og:image" content="([^"]+)"/)[1]);
     assert(fs.existsSync(folder+'/public'+image.pathname));
   }
   const filtered = await (await mf.dispatchFetch(site+'/leaderboard?edition=stv&ship=toryu&utm_source=social')).text();
   assert(filtered.includes('content="noindex, follow"') && filtered.includes('href="'+site+'/leaderboard"'));
   assert(filtered.includes('property="og:url" content="'+site+'/leaderboard?edition=arcade&amp;ship=toryu"'));
   const fixedBoard = await (await mf.dispatchFetch(site+'/leaderboard?edition=enhanced')).text();
   assert(fixedBoard.includes('href="'+site+'/leaderboard"') && fixedBoard.includes('content="noindex, follow"'));
   assert(fixedBoard.includes('property="og:url" content="'+site+'/leaderboard?edition=arcade&amp;scoring_fixes=on"'));
   const id = '0'.repeat(31);
   const ranked = await (await mf.dispatchFetch(site+'/r/'+id+'1')).text();
   assert(ranked.includes('Test Pilot · 2,137,490 points | Terra Diver replay') && ranked.includes('content="max-image-preview:large"'));
   for (const path of ['/pilot', '/r/'+id+'0', '/r/'+id+'2']) {
     const html = await (await mf.dispatchFetch(site+path)).text();
     assert(html.includes('content="noindex, follow"') && html.includes('property="og:title"'));
   }
   const pilot = await (await mf.dispatchFetch(site+'/pilots/'+id+'1?page=2')).text();
   assert(pilot.includes('Test Pilot – Terra Diver score history – Page 2') && pilot.includes('score-history.jpg'));
   for (const path of ['/', '/poll', '/leaderboard', '/privacy', '/accessibility', '/games/terra-diver-enhanced-edition']) {
     const html = await (await mf.dispatchFetch(site+path)).text();
     assert(html.includes('src="/site-analytics.js"') && html.includes('id="analytics-settings"') && html.includes('id="analytics-choice"'));
     assert(!html.includes('src="https://www.googletagmanager.com/'));
     if (path === '/privacy') assert(html.includes('Optional Google Analytics') && !html.includes('no advertising cookies or audience analytics scripts'));
   }
   for (const path of ['/pilot','/share','/r/'+id+'1','/pilots/'+id+'1']) {
     assert(!(await (await mf.dispatchFetch(site+path)).text()).includes('/site-analytics.js'));
   }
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
