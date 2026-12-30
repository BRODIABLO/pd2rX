const box = document.querySelector('#search input'), hits = document.getElementById('hits');
box.oninput = () => {
  const words = box.value.toLowerCase().trim();
  hits.replaceChildren();
  if (!words) return;
  const at = entry => entry[0].toLowerCase().indexOf(words);
  INDEX.filter(entry => at(entry) >= 0).sort((a, b) => at(a) - at(b)).slice(0, 10).forEach((entry, i) => {
    const link = document.createElement('a');
    link.textContent = entry[0];
    link.href = entry[1];
    if (!i) link.className = 'on';
    link.onclick = () => hits.replaceChildren();
    hits.append(link);
  });
};
box.onkeydown = event => { if (event.key === 'Enter' && hits.firstChild) hits.firstChild.click(); };
document.getElementById('mbtn').onclick = () => document.getElementById('side').classList.toggle('open');
