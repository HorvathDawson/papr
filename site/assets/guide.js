// Build guide: the buzzer picker, and ticks that stay ticked. Both are kept on this device only.
const store = {
  get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } },
  set(k, v) { try { if (v === null) localStorage.removeItem(k); else localStorage.setItem(k, v); } catch (e) {} },
};

const setBuzzer = (v) => {
  document.documentElement.dataset.buzzer = v;
  document.querySelectorAll('button[data-buzzer]').forEach((b) => b.setAttribute('aria-pressed', String(b.dataset.buzzer === v)));
  store.set('papr-build-buzzer', v);
};
setBuzzer(store.get('papr-build-buzzer') === 'off' ? 'off' : 'on');
document.querySelectorAll('button[data-buzzer]').forEach((b) => b.addEventListener('click', () => setBuzzer(b.dataset.buzzer)));

document.querySelectorAll('input[data-save]').forEach((box) => {
  const key = 'papr-build-' + box.dataset.save;
  box.checked = store.get(key) === '1';
  box.addEventListener('change', () => store.set(key, box.checked ? '1' : null));
});

// Overview: steps finished on their own pages.
document.querySelectorAll('a[data-step]').forEach((a) => {
  if (store.get('papr-build-step-' + a.dataset.step) === '1') { a.classList.add('is-done'); a.setAttribute('aria-label', a.textContent.trim() + ' (finished)'); }
});
