const REPO = "chocodev11/nola";
const $ = (s, el = document) => el.querySelector(s);
const el = (tag, cls, html) => {
  const n = document.createElement(tag);
  if (cls) n.className = cls;
  if (html) n.innerHTML = html;
  return n;
};
const icon = n => `<svg class="i"><use href="#${n}"/></svg>`;
const wait = ms => new Promise(r => setTimeout(r, ms));
const calm = matchMedia("(prefers-reduced-motion:reduce)").matches;
const phone = /Android|iPhone|iPad|iPod/i.test(navigator.userAgent);
const RELEASES = `https://github.com/${REPO}/releases/latest`;
const win = $("#win"), log = $("#log"), rows = $("#rows");
let setup = { url: RELEASES, name: "Installer cho Windows", size: "" };

const NOLA = `<div class="av"><img src="nola.svg" alt=""></div>`;
const av = (cls, t) => `<div class="av ${cls}">${t}</div>`;

const ask = ["Có bị khóa tài khoản không?", "Khác gì Zalo PC?", "Có mất phí không?", "Tải ở đâu?"];
const answers = [
  [/khoa|ban acc|cam|bay (nick|acc)|mat (nick|acc|tai khoan)/, "Có thể bị. Zalo không cho dùng ứng dụng bên thứ ba chưa được họ chấp thuận, và có quyền khóa tài khoản. Bạn nên thử bằng tài khoản phụ trước nha."],
  [/tai (o|ve|dau|app|nola|xuong)|download|^tai$|link|cai dat|cach cai/, () => file()],
  [/phi|tien|mua|free|quang cao/, "Miễn phí, và mã nguồn mở theo giấy phép MIT. Ai cũng xem được mình chạy thế nào."],
  [/khac|hon gi|zalo pc|tai sao|vi sao|co gi/, "Bạn chỉnh được giao diện, dịch tin nhắn tại chỗ, và sao lưu có khóa lên kho của riêng bạn. Đổi lại, bản Windows chưa gọi thoại và video được. Bấm các hội thoại bên cạnh để thử từng món."],
  [/goi|call/, "Trên Linux thì gọi thoại và video được. Trên Windows thì chưa."],
  [/mat khau|an toan|doc trom|du lieu|server|may chu|bao mat|virus|hack/, "Mình không có máy chủ riêng. App nối thẳng tới Zalo, tin nhắn lưu trên máy bạn, và bạn đăng nhập bằng cách quét mã QR."],
  [/mac|iphone|android|dien thoai|ios/, "Hiện mình chỉ chạy trên Windows và Linux."],
  [/linux|ubuntu|fedora|arch/, "Có chạy trên Linux. Xem các gói ở phần tải bên dưới trang nha."],
  [/sao luu|backup/, "Có. Bấm hội thoại “Kho sao lưu” để xem kho lưu trữ nhìn thấy gì."],
  [/ma nguon|github|source|code/, `Mã nguồn ở <a href="https://github.com/${REPO}">GitHub</a> nha.`],
  [/meo|cat/, "Meo."],
  [/^(hi|hello|alo|chao|xin chao|hey|e|oi)\b/, "Chào bạn! Muốn hỏi gì cứ gõ nha."]
];
const plain = s => s.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/đ/g, "d").trim();
const reply = q => {
  const hit = answers.find(([re]) => re.test(plain(q)));
  if (!hit) return `Câu này mình chưa biết trả lời. Bạn hỏi ở <a href="https://github.com/${REPO}/issues">GitHub</a> giúp mình nha.`;
  return typeof hit[1] === "function" ? hit[1]() : hit[1];
};
const file = () => `<a class="file" href="${phone ? "#tai" : setup.url}"><div class="ex">${icon("down")}</div><div><b>${setup.name}</b><span>${setup.size ? setup.size + ", bấm để tải" : "Bấm để tải"}</span></div></a>`;

const talks = {
  nola: { name: "Nola", sub: "Hỏi gì cũng được", last: "Hỏi mình trước khi tải nha", ava: NOLA, unread: 1, async open(t) {
    await bot(t, "Chào bạn, mình là Nola 👋");
    await bot(t, "Mình là một ứng dụng khác để nhắn Zalo trên máy tính. Bạn bè, nhóm chat vẫn y nguyên. Cửa sổ này bấm được, bạn cứ nghịch thử hoặc hỏi mình nha.");
    chips(t);
  }, send: (t, q) => bot(t, reply(q)).then(() => chips(t)) },

  ban: { name: "Hội bạn", sub: "4 thành viên", last: "Mai: Cả nhà ơi, tối nay ăn gì?", ava: av("g", "HB"), unread: 3, open(t) {
    put(t, "Cả nhà ơi, tối nay ăn gì?", { ava: av("g", "M"), who: "Mai", love: 2 });
    poll(t);
    const y = put(t, "今晩行けるよ！デザート持っていくね", { ava: av("v", "Y"), who: "Yuki", love: 0 });
    const tr = el("button", "tr", "Dịch");
    tr.onclick = async () => {
      tr.textContent = "Đang dịch…";
      await wait(calm ? 0 : 500);
      tr.replaceWith(el("span", "out", "Tối nay mình đi được! Mình mang món tráng miệng nha"));
      end(t);
    };
    $(".b", y).append(tr);
    t.box.append(el("div", "note", "Thử thả tim, chọn một món, bấm Dịch, hoặc nhắn gì đó cho cả nhóm."));
  }, async send(t) {
    const mine = t.box.lastElementChild;
    await wait(calm ? 0 : 700);
    love($(".b", mine), 1, true);
    await bot(t, ["Chốt luôn!", "Hợp lý 👍", "Haha đúng rồi"][t.n++ % 3], { ava: av("", "QH"), who: "Quang Huy" });
  } },

  look: { name: "Giao diện", sub: "Đổi thử, thấy liền", last: "Sáng, tối, góc bo, ảnh đại diện", ava: av("v", icon("brush")), async open(t) {
    await bot(t, "Thích kiểu nào thì bấm kiểu đó. Trong app còn chỉnh được độ rộng danh sách, khoảng cách và cỡ chữ.");
    const c = el("div", "b card", "<h4>Giao diện</h4>");
    c.append(
      seg("Độ sáng", [["Sáng", () => dark(false)], ["Tối", () => dark(true)]], () => +win.classList.contains("dark"), "tone"),
      seg("Góc bo", [["Ít", () => win.style.setProperty("--r", "5px")], ["Vừa", () => win.style.setProperty("--r", "16px")], ["Nhiều", () => win.style.setProperty("--r", "22px")]], () => 1),
      seg("Ảnh đại diện", [["Tròn", () => win.style.setProperty("--av", "50%")], ["Vuông bo góc", () => win.style.setProperty("--av", "28%")]], () => 0));
    wrap(t, c);
    put(t, "Trông ổn đó", { mine: true });
  }, send: (t, q) => bot(t, /toi|dark/.test(plain(q)) ? (dark(true), "Tắt đèn rồi nha.") : /sang|light/.test(plain(q)) ? (dark(false), "Bật đèn lại rồi nha.") : "Nhìn hợp mắt chưa? Gõ “tối” hoặc “sáng” cũng được nha.") },

  kho: { name: "Kho sao lưu", sub: "Chỉ bạn mở được", last: "Gõ thử một câu bí mật", ava: av("t", icon("lock")), async open(t) {
    await bot(t, "Nhắn một câu bất kỳ. Mình sẽ cho bạn xem kho lưu trữ nhìn thấy gì.");
  }, async send(t, q) {
    const c = el("div", "b card", `<small>Kho lưu trữ chỉ thấy</small><p class="code"></p>`);
    $(".code", c).textContent = await seal(q);
    await dots(t, 600);
    wrap(t, c);
    if (!t.n++) t.box.append(el("div", "note", "Trang này khóa thử bằng AES-GCM ngay trong trình duyệt. App thật dùng XChaCha20-Poly1305, khóa mở nằm ở máy bạn."));
    end(t);
  } },

  tai: { name: "Tải Nola", sub: "Windows và Linux", last: "Đã gửi 1 tệp", ava: av("s", icon("down")), unread: 1, async open(t) {
    await bot(t, phone ? "Nola chạy trên máy tính. Bạn mở trang này bằng máy tính để tải nha." : "Installer đây. Windows sẽ cảnh báo vì tệp chưa có chữ ký số, cách mở có ghi ở cuối trang.");
    await bot(t, file());
    await bot(t, "Nhớ là tài khoản có thể bị Zalo khóa, nên thử bằng tài khoản phụ trước.");
  }, send: (t, q) => bot(t, reply(q)) }
};

let now;
function end(t) { if (t === now) log.scrollTop = log.scrollHeight; }
function wrap(t, node, o = {}) {
  const m = el("div", "m" + (o.mine ? " mine" : ""), o.mine ? "" : o.ava || t.ava);
  m.append(node);
  t.box.append(m);
  end(t);
  return m;
}
function put(t, text, o = {}) {
  const b = el("div", "b", (o.who ? `<small>${o.who}</small>` : ""));
  if (o.raw) b.insertAdjacentHTML("beforeend", text); else b.append(text);
  if (o.love !== undefined) love(b, o.love);
  return wrap(t, b, o);
}
function love(b, n, on = false) {
  const h = el("button", "love");
  const draw = () => {
    h.innerHTML = icon("heart") + (n || "");
    h.setAttribute("aria-pressed", on);
    h.setAttribute("aria-label", `Thả tim, ${n} lượt`);
  };
  h.onclick = () => { on = !on; n += on ? 1 : -1; draw(); };
  draw();
  b.append(h);
}
async function dots(t, ms) {
  if (calm) return;
  const d = wrap(t, el("div", "b dots", "<i></i><i></i><i></i>"), t.typing);
  await wait(ms);
  d.remove();
}
async function bot(t, html, o = {}) {
  t.typing = o;
  await dots(t, Math.min(1100, 350 + html.replace(/<[^>]+>/g, "").length * 7));
  put(t, html, { ...o, raw: true });
}
function chips(t) {
  $(".chips", t.box)?.remove();
  const left = ask.filter(q => !t.asked?.includes(q));
  if (!left.length) return;
  const c = el("div", "chips");
  for (const q of left) {
    const b = el("button");
    b.type = "button";
    b.textContent = q;
    b.onclick = () => { (t.asked ??= []).push(q); c.remove(); say(q); };
    c.append(b);
  }
  t.box.append(c);
  end(t);
}
function poll(t) {
  const votes = { "Bún chả": 2, "Lẩu": 1, "Pizza": 1 };
  let pick;
  const c = el("div", "b card", "<small>Quang Huy</small><h4>Tối nay ăn gì?</h4>");
  const draw = () => {
    const all = Object.values(votes).reduce((a, b) => a + b);
    for (const b of c.querySelectorAll(".opt")) {
      const n = votes[b.dataset.k];
      b.style.setProperty("--w", `${n / all * 100}%`);
      b.lastChild.textContent = n;
      b.setAttribute("aria-pressed", b.dataset.k === pick);
    }
  };
  for (const k in votes) {
    const b = el("button", "opt", `<span>${k}</span><span></span>`);
    b.dataset.k = k;
    b.onclick = () => {
      if (pick) votes[pick]--;
      pick = pick === k ? undefined : k;
      if (pick) votes[pick]++;
      draw();
    };
    c.append(b);
  }
  draw();
  wrap(t, c, { ava: av("", "QH") });
}
function seg(label, opts, current, id) {
  const s = el("div", "set", `<span>${label}</span><div class="seg"></div>`);
  if (id) s.id = id;
  const g = s.lastChild;
  const mark = i => [...g.children].forEach((b, j) => b.setAttribute("aria-pressed", i === j));
  opts.forEach(([name, fn], i) => {
    const b = el("button", "", name);
    b.onclick = () => { fn(); mark(i); };
    g.append(b);
  });
  mark(current());
  return s;
}
function dark(on) {
  win.classList.toggle("dark", on);
  $("#dark").setAttribute("aria-pressed", on);
  talks.look.box?.querySelectorAll("#tone button").forEach((b, i) => b.setAttribute("aria-pressed", i === +on));
}
async function seal(text) {
  const key = await crypto.subtle.generateKey({ name: "AES-GCM", length: 256 }, false, ["encrypt"]);
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const out = new Uint8Array(await crypto.subtle.encrypt({ name: "AES-GCM", iv }, key, new TextEncoder().encode(text)));
  return btoa(String.fromCharCode(...iv, ...out));
}
function say(text) {
  const t = now;
  $(".chips", t.box)?.remove();
  put(t, text, { mine: true });
  t.queue = (t.queue || Promise.resolve()).then(() => t.send(t, text));
}
function go(id) {
  const t = talks[id];
  if (t === now) return;
  now = t;
  t.unread = 0;
  for (const r of rows.children) {
    r.setAttribute("aria-current", r.dataset.id === id);
    if (r.dataset.id === id) $("em", r)?.remove();
  }
  $("#hd").innerHTML = `${t.ava}<div><b>${t.name}</b><span>${t.sub}</span></div>`;
  if (!t.box) {
    t.box = el("div");
    t.box.style.display = "contents";
    t.n = 0;
    log.replaceChildren(t.box);
    t.queue = Promise.resolve(t.open(t));
  } else log.replaceChildren(t.box);
  end(t);
}

for (const [id, t] of Object.entries(talks)) {
  const r = el("button", "row", `${t.ava}<div><b>${t.name}</b><span>${t.last}</span></div>${t.unread ? `<em>${t.unread}</em>` : ""}`);
  r.dataset.id = id;
  r.onclick = () => go(id);
  rows.append(r);
}
document.querySelectorAll(".rail [data-go]").forEach(b => b.onclick = () => go(b.dataset.go));
$("#dark").onclick = () => dark(!win.classList.contains("dark"));
$("#find").oninput = e => {
  const q = plain(e.target.value);
  for (const r of rows.children) r.hidden = !plain(r.textContent).includes(q);
};
$("#cp").onsubmit = e => {
  e.preventDefault();
  const text = $("#msg").value.trim();
  if (!text) return;
  $("#msg").value = "";
  say(text);
};
setTimeout(() => go("nola"), calm ? 0 : 750);

$("#play").onclick = e => {
  const v = el("video");
  Object.assign(v, { src: "nola.mp4", controls: true, autoplay: true, playsInline: true });
  e.currentTarget.replaceWith(v);
  v.focus();
};

const get = $("#get");
if (phone) {
  get.textContent = "Gửi link sang máy tính";
  get.onclick = async e => {
    e.preventDefault();
    const url = location.origin + location.pathname;
    if (navigator.share) return navigator.share({ title: "Nola", url }).catch(() => {});
    await navigator.clipboard.writeText(url);
    get.textContent = "Đã chép link";
  };
}

const mb = n => `${Math.round(n / 1048576)} MB`;
fetch(`https://api.github.com/repos/${REPO}/releases/latest`)
  .then(r => r.ok ? r.json() : Promise.reject(r.status))
  .then(rel => {
    $("#ver").textContent = rel.tag_name.replace(/^v/, "");
    for (const a of $("#files").children) {
      const f = rel.assets.find(x => x.name.endsWith(a.dataset.f));
      if (!f) continue;
      a.href = f.browser_download_url;
      a.hidden = false;
      $("i", a).textContent = mb(f.size);
      if (a.dataset.f !== "-setup.exe") continue;
      setup = { url: f.browser_download_url, name: f.name, size: mb(f.size) };
      if (phone) continue;
      get.href = setup.url;
      get.innerHTML = `Tải cho Windows <small>${setup.size}</small>`;
    }
  })
  .catch(() => {});
