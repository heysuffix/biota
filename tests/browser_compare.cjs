const assert = require('node:assert/strict');
const { once } = require('node:events');
const fs = require('node:fs/promises');
const http = require('node:http');
const path = require('node:path');
const { chromium } = require('playwright');

const assets = {
    '/': ['index.html', 'text/html'],
    '/eco_land_wasm.mjs': ['eco_land_wasm.mjs', 'text/javascript'],
    '/eco_land_wasm.wasm': ['eco_land_wasm.wasm', 'application/wasm'],
    '/landscape-host.mjs': ['landscape-host.mjs', 'text/javascript'],
    '/landscape-worker.mjs': ['landscape-worker.mjs', 'text/javascript'],
};

async function main([directory, fixture, expectedFile, journalFile, executablePath]) {
    assert(executablePath, 'usage: node browser_compare.cjs WEB FIXTURE EXPECTED JOURNAL CHROMIUM');
    const expected = await fs.readFile(expectedFile);
    const server = http.createServer(async (request, response) => {
        const asset = assets[request.url];
        if (!asset) {
            response.writeHead(404).end();
            return;
        }
        try {
            const data = await fs.readFile(path.join(directory, asset[0]));
            response.writeHead(200, { 'Content-Type': asset[1], 'Cache-Control': 'no-store' }).end(data);
        } catch {
            response.writeHead(500).end();
        }
    });
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    let browser;
    try {
        browser = await chromium.launch({ executablePath });
        console.log('Chromium', browser.version());
        const page = await browser.newPage({ acceptDownloads: true });
        page.setDefaultTimeout(15000);
        const url = 'http://127.0.0.1:' + server.address().port;
        const wasm = '**/eco_land_wasm.wasm';
        const load = () => page.locator('#file').setInputFiles(fixture);
        const status = word => page.getByRole('status').getByText(word, { exact: true }).waitFor();

        await page.goto(url);
        await load();
        await status('Checkpoint loaded');
        await page.locator('#step').click();
        await status('Day advanced');
        const [download] = await Promise.all([page.waitForEvent('download'), page.locator('#save').click()]);
        assert.deepEqual(await fs.readFile(await download.path()), expected);

        // Run the journal in the real module worker and compare to the native checkpoint.
        const replayed = await page.evaluate(async ({ bytes, journal }) => {
            const worker = new Worker('/landscape-worker.mjs', { type: 'module' });
            let id = 0;
            const call = (method, args = []) => new Promise((resolve, reject) => {
                worker.onmessage = ({ data }) => data.error ? reject(new Error(data.error)) : resolve(data.result);
                worker.onerror = event => reject(new Error(event.message));
                worker.postMessage({ id: ++id, method, args });
            });
            try {
                await call('load', [new Uint8Array(bytes).buffer]);
                const info = await call('replay', [new Uint8Array(journal).buffer]);
                if (info.day !== '1') throw new Error('Unexpected replay day');
                return [...new Uint8Array(await call('save'))];
            } finally {
                worker.terminate();
            }
        }, { bytes: [...await fs.readFile(fixture)], journal: [...await fs.readFile(journalFile)] });
        assert.deepEqual(Buffer.from(replayed), expected);

        // Hold Wasm initialization while the worker receives a burst of messages.
        let release;
        const hold = new Promise(resolve => { release = resolve; });
        await page.route(wasm, async route => { await hold; await route.continue(); });
        const burst = page.evaluate(() => new Promise((resolve, reject) => {
            const worker = new Worker('/landscape-worker.mjs', { type: 'module' });
            const results = [];
            function finish(error) {
                clearTimeout(timeout);
                worker.terminate();
                if (error) reject(error);
                else resolve(results);
            }
            const timeout = setTimeout(() => finish(new Error('Worker queue test timed out')), 10000);
            worker.onerror = event => finish(new Error(event.message));
            worker.onmessage = ({ data }) => {
                results.push(data);
                if (data.error === 'Worker queue full') window.ecoQueueOverflow = true;
                if (results.length === 20) finish();
            };
            for (let id = 0; id < 20; id++) worker.postMessage({ id, method: 'info', args: [] });
        }));
        try {
            await page.waitForFunction(() => window.ecoQueueOverflow === true);
        } finally {
            release();
        }
        const replies = await burst;
        assert.equal(new Set(replies.map(reply => reply.id)).size, 20);
        assert.equal(replies.filter(reply => reply.error === 'Worker queue full').length, 4);
        assert.equal(replies.filter(reply => reply.error === 'No landscape loaded').length, 16);

        await page.unroute(wasm);
        await page.route(wasm, route => route.abort());
        await page.reload();
        await load();
        await page.waitForFunction(() => {
            const status = document.querySelector('#status').textContent;
            return status !== 'Waiting for a checkpoint.' && status !== 'Checkpoint loaded';
        });
        assert.equal(await page.locator('#step').isDisabled(), true);
        await page.unroute(wasm);
        await page.reload();
        await load();
        await status('Checkpoint loaded');
        await page.locator('#step').click();
        await status('Day advanced');
        console.log('Browser load, step, download, native replay parity, bounded queue, worker failure and reload passed');
    } finally {
        try {
            if (browser) await browser.close();
        } finally {
            server.close();
        }
    }
}
main(process.argv.slice(2)).catch(error => { console.error(error); process.exitCode = 1; });
