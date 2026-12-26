// A stand-in for clicker games made with Electron, such as Cookie Clicker.
// The window title tells what the page received.
const { app, BrowserWindow } = require('electron');
app.whenReady().then(() => {
  const w = new BrowserWindow({ x: 0, y: 0, width: 420, height: 320, autoHideMenuBar: true });
  w.loadFile('page.html');
});
app.on('window-all-closed', () => app.quit());
