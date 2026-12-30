// Plays the web version in a real browser without a window: serves the build's folder on this machine
// only, opens the page in Chrome, does the steps given and writes pictures and the page's messages.
//
//     node tools/web_play.mjs <folder with GalaxyEggbert.html> <output folder> <step>...
//
// Steps, one argument each:
//     "wait 3"            seconds
//     "until TEXT"        until a message of the page has TEXT in it (60 seconds at most, then it fails)
//     "key Enter"         presses and lets go a key, by its code: KeyA, ArrowUp, Escape, Space ...
//     "hold ArrowUp 2"    keeps it down for that many seconds
//     "type abc"          letters and digits, one after another
//     "click 400 240"     in the page's points
//     "touch 400 240"     a finger, down and up
//     "drag 100 380 100 320 2"  a finger from one place to another, kept there for that many seconds
//     "choose FILE"       the file given when the page next asks for one (a world to import)
//     "size 1000 600"     makes the page this large
//     "shot name"         writes name.png
//     "files /save"       writes the names of the files kept there into the messages
//     "reload"            loads the page again (what is saved stays)
//     "lose"  "restore"   takes the graphics away from the page as a browser may, and gives them back
//     "away"  "back"      goes to another tab of the browser and returns
//     "speed 5"           counts the pictures drawn in that many seconds
//     "eval CODE"         JavaScript in the page; its value goes into the messages
//     "get /a.png"        writes that file of the game's into the output folder
//
// GAME_ARGS="--golden-capture ..." and GAME_ENV="GALAXY_EFFECTS=ultra ..." start the game with these, as
// on the other systems. STEADY_CLOCK=1 lets the page's time go on by a sixtieth of a second with every picture,
// however long it took: then every run draws the same pictures. Ultra moves each picture by its own fraction of
// a pixel, so two versions agree only when they have drawn equally many: SKIP_PICTURES=1 leaves one out at the
// start (0.5.0 draws one less than the versions after it).
//
// Node from the Emscripten SDK is enough; CHROME names another browser than google-chrome, CHROME_FLAGS
// other settings than those by which Chrome draws with a Linux computer's graphics card. The sound is off.
// What the page downloads (a world exported) goes into the output folder too. The messages are in messages.txt; the exit code is 1 when a step failed or the page had an error.

import { spawn } from 'node:child_process';
import { createReadStream, existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { extname, join, normalize, resolve } from 'node:path';

const [folder, output, ...steps] = process.argv.slice(2);
if (!folder || !output || steps.length === 0) {
    console.error('Usage: node tools/web_play.mjs <folder with GalaxyEggbert.html> <output folder> <step>...');
    process.exit(2);
}
const root = resolve(folder);
mkdirSync(output, { recursive: true });
const sleep = seconds => new Promise(done => setTimeout(done, seconds * 1000));

// --- The page's server ---------------------------------------------------------------------------
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = createServer((request, response) => {
    const path = join(root, normalize(decodeURIComponent(new URL(request.url, 'http://local').pathname)));
    if (!path.startsWith(root) || !existsSync(path) || !statSync(path).isFile()) {
        response.writeHead(404).end();
        return;
    }
    response.writeHead(200, {
        'Content-Type': types[extname(path)] ?? 'application/octet-stream',
        'Content-Length': statSync(path).size,
    });
    createReadStream(path).pipe(response);
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const page = `http://127.0.0.1:${server.address().port}/GalaxyEggbert.html`;

// --- The browser ---------------------------------------------------------------------------------
const profile = mkdtempSync(join(tmpdir(), 'galaxy-web-'));
const browser = spawn(process.env.CHROME ?? 'google-chrome', [
    '--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run',
    '--disable-extensions', '--disable-background-networking', '--disable-sync', '--mute-audio',
    '--window-size=800,480',
    ...(process.env.CHROME_FLAGS ?? '--use-angle=gl-egl --ignore-gpu-blocklist').split(' '), 'about:blank',
], { stdio: ['ignore', 'ignore', 'pipe'] });

const address = await new Promise((found, failed) => {
    let text = '';
    browser.stderr.on('data', data => {
        text += data;
        const match = text.match(/DevTools listening on (ws:\S+)/);
        if (match) found(match[1]);
    });
    browser.on('exit', code => failed(new Error(`the browser ended (${code}): ${text}`)));
});
const port = new URL(address).port;
const target = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(one => one.type === 'page');

const socket = new WebSocket(target.webSocketDebuggerUrl);
await new Promise(done => socket.addEventListener('open', done, { once: true }));
const waiting = new Map();
let lastId = 0;
function send(method, params = {}) {
    const id = ++lastId;
    socket.send(JSON.stringify({ id, method, params }));
    return new Promise((done, failed) => waiting.set(id, { done, failed }));
}

let chosenFile; // for the page's next question for a file
const messages = [];
let pageErrors = 0;
function note(text) {
    messages.push(text);
    console.log(text);
}
socket.addEventListener('message', ({ data }) => {
    const { id, method, params, result, error } = JSON.parse(data);
    if (id) {
        const { done, failed } = waiting.get(id);
        waiting.delete(id);
        if (error) failed(new Error(error.message));
        else done(result);
    } else if (method === 'Runtime.consoleAPICalled') {
        note(`[${params.type}] ` + params.args.map(one => one.value ?? one.description ?? '').join(' '));
    } else if (method === 'Runtime.exceptionThrown') {
        ++pageErrors;
        const { text, exception } = params.exceptionDetails;
        note(`[page error] ${text} ${exception?.description ?? exception?.value ?? ''}`);
    } else if (method === 'Page.fileChooserOpened') {
        note(`the page asks for a file: ${chosenFile ?? 'none given'}`);
        if (chosenFile) send('DOM.setFileInputFiles', { files: [chosenFile], backendNodeId: params.backendNodeId });
    }
});

async function evaluate(code) {
    const { result, exceptionDetails } = await send('Runtime.evaluate',
        { expression: code, awaitPromise: true, returnByValue: true });
    if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
    return result.value;
}

// --- The steps -----------------------------------------------------------------------------------
const named = {
    Enter: ['Enter', 13], Escape: ['Escape', 27], Space: [' ', 32], Tab: ['Tab', 9], Backspace: ['Backspace', 8],
    ArrowLeft: ['ArrowLeft', 37], ArrowUp: ['ArrowUp', 38], ArrowRight: ['ArrowRight', 39], ArrowDown: ['ArrowDown', 40],
    ShiftLeft: ['Shift', 16], ControlLeft: ['Control', 17],
};
function keyEvent(code) {
    const letter = code.match(/^(?:Key|Digit)(.)$/);
    const other = code.match(/^F(\d+)$/);
    if (letter) return { code, key: letter[1].toLowerCase(), windowsVirtualKeyCode: letter[1].charCodeAt(0) };
    if (other) return { code, key: code, windowsVirtualKeyCode: 111 + Number(other[1]) };
    if (!named[code]) throw new Error(`no key ${code}`);
    return { code, key: named[code][0], windowsVirtualKeyCode: named[code][1] };
}
async function press(code, seconds) {
    const key = keyEvent(code);
    await send('Input.dispatchKeyEvent', { type: 'rawKeyDown', ...key });
    if (key.key.length === 1) await send('Input.dispatchKeyEvent', { type: 'char', ...key, text: key.key });
    await sleep(seconds);
    await send('Input.dispatchKeyEvent', { type: 'keyUp', ...key });
    await sleep(0.05);
}

let seen = 0; // messages before this one have been looked at by "until"
const actions = {
    wait: seconds => sleep(Number(seconds)),
    until: async (...words) => {
        const text = words.join(' ');
        for (let i = 0; i < 600; ++i) {
            const found = messages.findIndex((message, index) => index >= seen && message.includes(text));
            if (found >= 0) {
                seen = found + 1;
                return;
            }
            await sleep(0.1);
        }
        throw new Error('it was never said');
    },
    key: code => press(code, 0.1),
    hold: (code, seconds) => press(code, Number(seconds)),
    type: async text => {
        for (const letter of text) await press(/\d/.test(letter) ? `Digit${letter}` : `Key${letter.toUpperCase()}`, 0.06);
    },
    click: async (x, y) => {
        const mouse = { x: Number(x), y: Number(y), button: 'left', clickCount: 1 };
        await send('Input.dispatchMouseEvent', { ...mouse, type: 'mouseMoved', button: 'none' });
        await sleep(0.1);
        await send('Input.dispatchMouseEvent', { ...mouse, type: 'mousePressed' });
        await sleep(0.1);
        await send('Input.dispatchMouseEvent', { ...mouse, type: 'mouseReleased' });
    },
    touch: async (x, y) => {
        await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: Number(x), y: Number(y) }] });
        await sleep(0.15);
        await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    },
    drag: async (x, y, toX, toY, seconds) => {
        const at = (across, down) => [{ x: Number(across), y: Number(down) }];
        await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: at(x, y) });
        await sleep(0.1);
        await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: at(toX, toY) });
        await sleep(Number(seconds));
        await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    },
    choose: async (...words) => {
        chosenFile = resolve(words.join(' '));
        await send('Page.setInterceptFileChooserDialog', { enabled: true });
    },
    size: (width, height) => send('Emulation.setDeviceMetricsOverride',
        { width: Number(width), height: Number(height), deviceScaleFactor: 1, mobile: false }),
    shot: async name => {
        const { data } = await send('Page.captureScreenshot', { format: 'png' });
        writeFileSync(join(output, `${name}.png`), Buffer.from(data, 'base64'));
    },
    files: async path => note(`${path}: ` + await evaluate(`FS.readdir(${JSON.stringify(path)}).slice(2).join(' ')`)),
    reload: async () => {
        seen = messages.length;
        await send('Page.reload');
    },
    lose: () => evaluate(`(window.galaxyLost = Module.canvas.getContext('webgl2').getExtension('WEBGL_lose_context')).loseContext()`),
    restore: () => evaluate('window.galaxyLost.restoreContext()'),
    away: async () => {
        const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
        await send('Target.activateTarget', { targetId });
    },
    back: () => send('Page.bringToFront'),
    speed: async seconds => {
        const pictures = await evaluate(`new Promise(done => {
            const times = [], end = performance.now() + ${Number(seconds) * 1000};
            const next = now => { times.push(now); if (now < end) requestAnimationFrame(next); else done(times); };
            requestAnimationFrame(next); })`);
        const gaps = pictures.slice(1).map((time, i) => time - pictures[i]).sort((a, b) => a - b);
        const at = share => gaps[Math.floor(share * (gaps.length - 1))].toFixed(1);
        note(`${gaps.length} pictures in ${seconds} s; milliseconds between two: median ${at(0.5)}, 95 % ${at(0.95)}, longest ${at(1)}`);
    },
    get: async path => writeFileSync(join(output, path.split('/').pop()), Buffer.from(await evaluate(`(() => {
        const bytes = FS.readFile(${JSON.stringify(path)});
        let text = '';
        for (let i = 0; i < bytes.length; i += 32768) text += String.fromCharCode(...bytes.subarray(i, i + 32768));
        return btoa(text); })()`), 'base64')),
    eval: async (...code) => note(`eval: ${JSON.stringify(await evaluate(code.join(' ')))}`),
};

let failed = false;
try {
    await send('Runtime.enable');
    await send('Page.enable');
    await send('Browser.setDownloadBehavior', { behavior: 'allow', downloadPath: resolve(output) });
    await actions.size(800, 480);
    // The page's Module, as it is set, gets the arguments and the environment.
    const args = JSON.stringify(process.env.GAME_ARGS?.split(' ') ?? []);
    const variables = JSON.stringify(Object.fromEntries((process.env.GAME_ENV?.split(' ') ?? []).map(one => one.split('='))));
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `{
        let module;
        Object.defineProperty(window, 'Module', { get: () => module, set: value => {
            module = value;
            module.arguments = ${args};
            module.preRun = [].concat(module.preRun ?? [], () => { Object.assign(ENV, ${variables}); });
        } }); }` });
    if (process.env.STEADY_CLOCK === '1') await send('Page.addScriptToEvaluateOnNewDocument', { source: `{
        const next = window.requestAnimationFrame.bind(window);
        let time = 0, asked = 0, pictures = 0, picture;
        window.requestAnimationFrame = draw => next(shown => {
            if (shown !== picture) {
                picture = shown;
                ++pictures;
                const skip = pictures > 20 && pictures <= 20 + ${Number(process.env.SKIP_PICTURES ?? 0)};
                time += (skip ? 2 : 1) * (1000 / 60 + 0.001);
                asked = 0;
            }
            draw(time);
        });
        // Whoever waits for the time to pass, asking again and again, is not kept for ever.
        performance.now = () => ++asked > 100000 ? ++time : time;
        const started = Date.now();
        Date.now = () => started + Math.floor(performance.now()); }` });
    await send('Page.navigate', { url: page });
    for (const step of steps) {
        const [name, ...rest] = step.split(' ');
        try {
            if (!actions[name]) throw new Error('no such step');
            await actions[name](...rest);
        } catch (error) {
            note(`FAILED step "${step}": ${error.message}`);
            await actions.shot('failed').catch(() => {});
            failed = true;
            break;
        }
    }
} finally {
    writeFileSync(join(output, 'messages.txt'), messages.join('\n') + '\n');
    browser.removeAllListeners('exit');
    const gone = new Promise(done => browser.on('exit', done));
    browser.kill();
    await gone;
    server.close();
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    // The browser's own downloads, cut off by its end.
    for (const name of readdirSync(output)) if (name.endsWith('.crdownload')) rmSync(join(output, name));
}
process.exit(failed || pageErrors > 0 ? 1 : 0);
