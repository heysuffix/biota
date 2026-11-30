import createModule from './eco_land_wasm.mjs';
import {LandscapeHost} from './landscape-host.mjs';

const ready = createModule().then(module => ({host: new LandscapeHost(module)})).catch(error => ({error}));
const methods = new Set(['load', 'info', 'step', 'replay', 'save', 'cells', 'close']);
let queue = Promise.resolve();
let pending = 0;
self.onmessage = ({data}) => {
    const id = data?.id;
    if (pending >= 16) { self.postMessage({id, error: 'Worker queue full'}); return; }
    pending++;
    queue = queue.then(async () => {
        try {
            if (!data || !methods.has(data.method) || !Array.isArray(data.args) || data.args.length > 2)
                throw new Error('Invalid request');
            const {host, error} = await ready;
            if (error) throw error;
            const result = host[data.method](...data.args);
            self.postMessage({id, result}, result instanceof ArrayBuffer ? [result] : []);
        } catch (error) {
            self.postMessage({id, error: String(error.message || error)});
        } finally { pending--; }
    });
};
