// Stand-ins for clicker games made with Electron. The window title tells what
// the page received. With "cookie" it opens the real Cookie Clicker website.
const { app, BrowserWindow } = require('electron');
const cookie = process.argv.includes('cookie');
const state = `(() => {
  const g = window.Game, c = document.getElementById('bigCookie');
  if (!g || !g.ready || !c) return 'loading';
  const r = c.getBoundingClientRect();
  return 'ready cookieClicks=' + g.cookieClicks + ' cookies=' + Math.floor(g.cookies) + ' ' + document.visibilityState +
    ' focus=' + document.hasFocus() + ' @' + Math.round(r.x + r.width / 2) + ',' + Math.round(r.y + r.height / 2);
})()`;
app.whenReady().then(async () => {
  const w = new BrowserWindow({ x: 0, y: 0, width: cookie ? 1000 : 420, height: cookie ? 700 : 320, autoHideMenuBar: true, title: 'Electron target' });
  if (!cookie) return w.loadFile('page.html');
  w.on('page-title-updated', e => e.preventDefault());
  await w.loadURL('https://orteil.dashnet.org/cookieclicker/').catch(e => w.setTitle('Electron target ' + e));
  await w.webContents.executeJavaScript(`localStorage.setItem('CookieClickerLang', 'EN')`);
  await w.loadURL('https://orteil.dashnet.org/cookieclicker/').catch(e => w.setTitle('Electron target ' + e));
  setInterval(() => w.webContents.executeJavaScript(state).then(s => w.setTitle('Electron target ' + s), e => w.setTitle('Electron target ' + e)), 200);
});
app.on('window-all-closed', () => app.quit());
