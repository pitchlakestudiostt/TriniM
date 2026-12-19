'use strict';

const lines    = document.getElementById('lines');
const composer = document.getElementById('composer');
const input    = document.getElementById('input');
const channel  = document.getElementById('channel');

let currentChannel = 'global';

function add(line) {
  const el = document.createElement('div');
  el.className = 'line';
  el.innerHTML =
    `<span class="ch">${esc(line.channel || 'global')}</span>` +
    `<span class="from">${esc(line.from || '')}</span>` +
    `<span>${esc(line.text || '')}</span>`;
  lines.prepend(el);
  while (lines.children.length > 50) lines.removeChild(lines.lastChild);
}

function esc(s) {
  return String(s)
    .replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');
}

window.addEventListener('message', (ev) => {
  const m = ev.data;
  if (!m) return;
  if (m.type === 'line')  add(m.payload);
  if (m.type === 'clear') lines.replaceChildren();
  if (m.type === 'focus') {
    composer.hidden = false;
    input.value = '';
    input.focus();
  }
});

composer.addEventListener('submit', (ev) => {
  ev.preventDefault();
  const text = input.value.trim();
  if (text) {
    if (text.startsWith('/channel ')) {
      currentChannel = text.slice(9).trim() || 'global';
      channel.textContent = currentChannel;
    } else {
      fetch(`https://${GetParentResourceName()}/chat.send`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ text, channel: currentChannel }),
      });
    }
  }
  composer.hidden = true;
  fetch(`https://${GetParentResourceName()}/chat.close`, { method: 'POST', body: '{}' });
});

document.addEventListener('keydown', (e) => {
  if (e.key === 'Escape' && !composer.hidden) {
    composer.hidden = true;
    fetch(`https://${GetParentResourceName()}/chat.close`, { method: 'POST', body: '{}' });
  }
});

function GetParentResourceName() { return (window.GetParentResourceName && GetParentResourceName()) || 'chat'; }
