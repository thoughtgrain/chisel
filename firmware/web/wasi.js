// A minimal WASI for MAGPIE in the browser: no files (the card isn't here), a clock,
// and stderr to the console. Every file call answers "not here", which MAGPIE already
// handles (it says so on screen).
function magpieWasi(getMemory) {
  const ENOSYS = 52, EBADF = 8, ENOENT = 44;
  let line = '';
  const view = () => new DataView(getMemory().buffer);
  const calls = {
    fd_write(fd, iovs, n, written) {
      const v = view(), mem = new Uint8Array(getMemory().buffer);
      let total = 0;
      for (let i = 0; i < n; i++) {
        const p = v.getUint32(iovs + i * 8, true), len = v.getUint32(iovs + i * 8 + 4, true);
        line += new TextDecoder().decode(mem.subarray(p, p + len));
        total += len;
      }
      let k;
      while ((k = line.indexOf('\n')) >= 0) { console.log(line.slice(0, k)); line = line.slice(k + 1); }
      v.setUint32(written, total, true);
      return 0;
    },
    clock_time_get(id, precision, out) { view().setBigUint64(out, BigInt(Math.round(performance.now() * 1e6)), true); return 0; },
    environ_sizes_get(count, size) { const v = view(); v.setUint32(count, 0, true); v.setUint32(size, 0, true); return 0; },
    environ_get() { return 0; },
    fd_prestat_get() { return EBADF; },
    fd_prestat_dir_name() { return EBADF; },
    path_open() { return ENOENT; },
    path_filestat_get() { return ENOENT; },
    path_create_directory() { return ENOENT; },
    path_remove_directory() { return ENOENT; },
    path_unlink_file() { return ENOENT; },
    path_rename() { return ENOENT; },
    fd_close() { return 0; },
    fd_fdstat_get() { return EBADF; },
    fd_fdstat_set_flags() { return ENOSYS; },
    fd_read() { return EBADF; },
    fd_readdir() { return EBADF; },
    fd_seek() { return EBADF; },
    proc_exit(code) { throw new Error('exit ' + code); },
  };
  // A browser won't start a program that asks for even one call that isn't here, whether or not it
  // would ever make it. So anything else gets the answer a missing call gives, and MAGPIE goes on.
  return new Proxy(calls, { get: (all, name) => all[name] || (() => ENOSYS) });
}
if (typeof module !== 'undefined') module.exports = { magpieWasi };
