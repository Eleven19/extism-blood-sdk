// JavaScript (extism-js) plug-in calling a custom host function in `extism:host/user`.
const { shout } = Host.getFunctions();

function loud() {
  const mem = Memory.fromString(Host.inputString());
  const offset = shout(mem.offset);
  const reply = Memory.find(offset).readString();
  Host.outputString(`${reply}!`);
}

module.exports = { loud };
