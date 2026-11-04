// The environment of node for the program (Emscripten's ENV is a fake)
Module.preRun = Module.preRun || [];
Module.preRun.push(() => { Object.assign(ENV, process.env); });
