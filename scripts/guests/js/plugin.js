// JavaScript (extism-js) plug-in covering config, variables and errors.
function count_vowels() {
  const vowels = Config.get("vowels") || "aeiouAEIOU";
  const text = Host.inputString();
  let count = 0;
  for (let i = 0; i < text.length; i++) {
    if (vowels.includes(text[i])) count += 1;
  }
  const prev = parseInt(Var.getString("total") || "0", 10) || 0;
  const total = prev + count;
  Var.set("total", String(total));
  Host.outputString(JSON.stringify({ count, total, vowels }));
}

function fail_empty() {
  const text = Host.inputString();
  if (!text.length) throw new Error("input is empty");
  Host.outputString(text);
}

module.exports = { count_vowels, fail_empty };
