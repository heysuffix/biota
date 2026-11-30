const FRAME_LIMIT = 256 * 1024 * 1024 + 24;
const JOURNAL_LIMIT = 4 * 1024 * 1024 + 24;
const CELL_SIZE = 112;

export class LandscapeHost {
    constructor(module) {
        this.m = module;
        this.handle = 0;
        if (module._eco_land_abi() !== 1) throw new Error('Unsupported landscape ABI');
    }
    check(status) {
        if (status) throw new Error(this.m.UTF8ToString(this.m._eco_land_error()));
    }
    memory(size, fn) {
        const ptr = this.m._malloc(size);
        if (!ptr) throw new Error('Wasm allocation failed');
        try { return fn(ptr); } finally { this.m._free(ptr); }
    }
    data() { return new DataView(this.m.HEAPU8.buffer); }
    requireHandle() {
        if (!this.handle) throw new Error('No landscape loaded');
        return this.handle;
    }
    bytes(buffer, limit, fn) {
        if (!(buffer instanceof ArrayBuffer) || buffer.byteLength < 24 || buffer.byteLength > limit)
            throw new Error('Invalid frame size');
        return this.memory(buffer.byteLength, ptr => {
            this.m.HEAPU8.set(new Uint8Array(buffer), ptr);
            return fn(ptr, BigInt(buffer.byteLength));
        });
    }
    load(buffer) {
        this.bytes(buffer, FRAME_LIMIT, (ptr, size) => this.memory(4, out => {
            this.check(this.m._eco_land_load(ptr, size, out));
            const next = this.data().getUint32(out, true);
            if (!next) throw new Error('Null native handle');
            this.close();
            this.handle = next;
        }));
        return this.info();
    }
    close() {
        if (this.handle) this.m._eco_land_destroy(this.handle);
        this.handle = 0;
    }
    info() {
        const handle = this.requireHandle();
        return this.memory(48, ptr => {
            this.check(this.m._eco_land_get_info(handle, ptr));
            const view = this.data();
            return Object.fromEntries(['revision', 'day', 'cells', 'water', 'carbon', 'nitrogen']
                .map((name, i) => [name, view.getBigUint64(ptr + 8 * i, true).toString()]));
        });
    }
    step(days = 1) {
        if (!Number.isInteger(days) || days < 1 || days > 32) throw new Error('Day limit');
        const info = this.info();
        if (BigInt(info.cells) * BigInt(days) > 1048576n) throw new Error('Cell-day limit');
        // A request can commit several days. Callers can query info after an error.
        for (let i = 0; i < days; i++) {
            this.check(this.m._eco_land_step(this.handle, BigInt(this.info().revision), 1));
        }
        return this.info();
    }
    replay(buffer) {
        const info = this.info();
        this.bytes(buffer, JOURNAL_LIMIT, (ptr, size) => {
            this.check(this.m._eco_land_replay(this.handle, BigInt(info.revision), ptr, size, 1));
        });
        return this.info();
    }
    save() {
        const handle = this.requireHandle(), revision = BigInt(this.info().revision);
        return this.memory(8, out => {
            this.check(this.m._eco_land_save(handle, revision, 0, 0n, out));
            const size = this.data().getBigUint64(out, true);
            if (size < 24n || size > BigInt(FRAME_LIMIT)) throw new Error('Native frame limit');
            return this.memory(Number(size), ptr => {
                this.check(this.m._eco_land_save(handle, revision, ptr, size, out));
                if (this.data().getBigUint64(out, true) !== size) throw new Error('Frame size changed');
                return this.m.HEAPU8.slice(ptr, ptr + Number(size)).buffer;
            });
        });
    }
    cells(offset = 0, capacity = 256) {
        const info = this.info();
        if (!Number.isInteger(offset) || offset < 0 || BigInt(offset) > BigInt(info.cells) ||
            !Number.isInteger(capacity) || capacity < 1 || capacity > 4096) throw new Error('Page limit');
        return this.memory(8, out => this.memory(capacity * CELL_SIZE, ptr => {
            this.check(this.m._eco_land_read_cells(this.handle, BigInt(info.revision), BigInt(offset), ptr, BigInt(capacity), out));
            const view = this.data(), count = view.getBigUint64(out, true);
            if (count > BigInt(capacity)) throw new Error('Native page length');
            const cells = [];
            for (let i = 0; i < Number(count); i++) {
                const p = ptr + i * CELL_SIZE;
                cells.push({x: view.getInt32(p, true), y: view.getInt32(p+4, true),
                    elevation: view.getInt32(p+8, true), fire: view.getUint32(p+24, true),
                    surface: view.getBigUint64(p+48, true).toString(),
                    groundwater: view.getBigUint64(p+56, true).toString(),
                    cohorts: view.getUint32(p+104, true)});
            }
            return {revision: info.revision, offset, cells};
        }));
    }
}
