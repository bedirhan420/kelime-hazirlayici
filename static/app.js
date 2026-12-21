// Kelime Kitap Hazırlayıcı · arayüz
// Kitap sunucuda işlenir (app.py). Bu dosya yükleme, önizleme, bölüm düzenleme ve indirmeyi yönetir.
(() => {
  const $ = id => document.getElementById(id);
  const esc = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;" }[c]));
  const sayi = n => n.toLocaleString("tr-TR");
  const sureYaz = (n, h) => `${Math.floor(n / h / 60)} sa ${Math.floor(n / h % 60)} dk`;
  const sadeHarf = s => s.replace(/[^\p{L}\p{N}]/gu, "");

  let K = null;            // sunucudan gelen kitap özeti
  const onbellek = {};     // bölüm kayıtları
  let calisiyor = false;

  // ─── sunucu durumu ───
  fetch("/api/durum").then(r => r.json()).then(d => {
    const parca = [
      [d.poppler, "PDF okuyucu (Poppler)", "Poppler yok: PDF açılamaz"],
      [d.kok_motoru === "zeyrek", "Türkçe kök analizi: Zemberek (zeyrek)", "zeyrek yok: basit kök tahmini"],
      [d.pypdf, "PDF yer imleri (pypdf)", "pypdf yok: yer imleri okunmaz"],
    ];
    $("durum").innerHTML = parca.map(([ok, e, h]) => `<span class="${ok ? "ok" : "yok"}">${esc(ok ? e : h)}</span>`).join("");
  }).catch(() => {});

  // ─── yükleme ───
  const ilerle = (t, p) => { $("progT").textContent = t; $("progB").style.width = Math.round(p * 100) + "%"; };
  function isle(dosya) {
    if (calisiyor || !dosya) return;
    calisiyor = true;
    $("err").hidden = true; $("prog").hidden = false; $("prog").classList.remove("bekle");
    ilerle(`${dosya.name} yükleniyor`, 0);
    const fd = new FormData();
    fd.append("dosya", dosya);
    fd.append("baslik", $("oBaslik").value.trim());
    fd.append("dil", $("oDil").value);
    fd.append("sayfa", $("oSayfa").value.trim());
    fd.append("dipnot", $("oDipnot").checked ? "1" : "0");
    fd.append("ekler", $("oEk").checked ? "1" : "0");
    fd.append("yerimi_yok", $("oYerImi").checked ? "1" : "0");
    const x = new XMLHttpRequest();
    x.open("POST", "/api/hazirla");
    x.upload.onprogress = e => { if (e.lengthComputable) ilerle(`${dosya.name} yükleniyor`, e.loaded / e.total); };
    x.upload.onload = () => { ilerle("Kitap hazırlanıyor: bölümler, dipnotlar, kökler…", 1); $("prog").classList.add("bekle"); };
    x.onload = () => {
      calisiyor = false; $("prog").classList.remove("bekle");
      let d; try { d = JSON.parse(x.responseText); } catch { d = { hata: "Sunucudan anlaşılmayan bir yanıt geldi." }; }
      if (x.status !== 200 || d.hata) { goster_hata(d.hata || `Sunucu hatası (${x.status})`); return; }
      $("prog").hidden = true;
      K = d; for (const k in onbellek) delete onbellek[k];
      goster();
    };
    x.onerror = () => { calisiyor = false; goster_hata("Sunucuya ulaşılamadı. app.py çalışıyor mu?"); };
    x.send(fd);
  }
  function goster_hata(m) { $("prog").hidden = true; $("err").textContent = m; $("err").hidden = false; }

  $("pick").onclick = () => $("file").click();
  $("file").onchange = e => { isle(e.target.files[0]); e.target.value = ""; };
  const dz = $("drop");
  ["dragenter", "dragover"].forEach(ev => dz.addEventListener(ev, e => { e.preventDefault(); dz.classList.add("on"); }));
  ["dragleave", "drop"].forEach(ev => dz.addEventListener(ev, e => { e.preventDefault(); dz.classList.remove("on"); }));
  dz.addEventListener("drop", e => isle(e.dataTransfer.files[0]));
  dz.addEventListener("submit", e => e.preventDefault());

  // ─── sonuç ───
  function goster() {
    $("res").hidden = false;
    $("rBaslik").value = K.ad;
    const kok = K.dil === "tr" ? ` · kökler: ${K.kok_motoru === "zeyrek" ? "Zemberek" : "basit tahmin"}` : "";
    $("rKaynak").textContent = `${K.kaynak} · ${K.tur} · ${K.dil === "tr" ? "Türkçe" : "İngilizce"}${kok} · ${K.sure} sn'de hazırlandı`;
    kpi(); bolumListesi(); raporGoster(); onizlemeKur();
    $("dlNot").textContent = "";
    $("res").scrollIntoView({ behavior: "smooth", block: "start" });
  }
  function kpi() {
    const ok = K.bolumler.filter(b => !b.atla), n = ok.reduce((a, b) => a + b.kelime, 0);
    $("kpi").innerHTML = [[sayi(n), "okunacak kelime"], [`${ok.length} / ${K.bolumler.length}`, "bölüm"],
      [sureYaz(n, 300), "300 kelime/dk"], [sureYaz(n, 450), "450 kelime/dk"]]
      .map(x => `<div><b>${esc(x[0])}</b><span>${esc(x[1])}</span></div>`).join("");
  }
  function bolumListesi() {
    $("chs").innerHTML = K.bolumler.map((b, i) => `<div class="ch${b.atla ? " off" : ""}" data-i="${i}">
      <input type="checkbox" ${b.atla ? "" : "checked"} aria-label="Bu bölüm okunsun">
      <div>${b.kisim ? `<small>${esc(b.kisim)}</small>` : ""}<input type="text" value="${esc(b.baslik)}" aria-label="Bölüm başlığı"></div>
      <span class="k">${sayi(b.kelime)}</span><button type="button">Önizle</button></div>`).join("");
  }
  $("chs").addEventListener("change", e => {
    const d = e.target.closest(".ch"); if (!d) return;
    const b = K.bolumler[+d.dataset.i];
    if (e.target.type === "checkbox") { b.atla = !e.target.checked; d.classList.toggle("off", b.atla); kpi(); }
    else { b.baslik = e.target.value.trim() || b.baslik; secenekler(); }
  });
  $("chs").addEventListener("click", e => { if (e.target.tagName === "BUTTON") bolumSec(+e.target.closest(".ch").dataset.i); });
  function raporGoster() {
    $("notes").innerHTML = K.notlar.map(n => `<li>${esc(n)}</li>`).join("");
    $("rm").innerHTML = K.atilan.length ? K.atilan.map(([k, v]) => `<b>${sayi(v)}</b><span>${esc(k)}</span>`).join("")
      : `<span></span><span class="mute">Temizlenecek bir şey çıkmadı.</span>`;
    $("sus").textContent = K.supheli.length ? "Olası OCR hataları: " + K.supheli.join(", ") : "";
  }

  // ─── indirme ───
  $("dl").onclick = async () => {
    if (!K) return;
    $("dl").disabled = true; $("dlNot").textContent = "Paket hazırlanıyor…";
    const duzen = { ad: $("rBaslik").value, bolumler: K.bolumler.map(b => ({ baslik: b.baslik, atla: b.atla })) };
    try {
      // Mac uygulamasında: Kaydet penceresi açılır, ZIP seçilen yere yazılır
      if (window.pywebview && window.pywebview.api && window.pywebview.api.kaydet) {
        const s = await window.pywebview.api.kaydet(K.id, duzen);
        if (s && s.hata) throw new Error(s.hata);
        $("dlNot").textContent = s && s.yol ? `Kaydedildi: ${s.yol}. Klasörü SD kartın kitaplar klasörüne kopyala.` : "Kaydetme iptal edildi.";
        return;
      }
      const r = await fetch(`/api/is/${K.id}/paket`, {
        method: "POST", headers: { "Content-Type": "application/json" },
        body: JSON.stringify(duzen)
      });
      if (!r.ok) { const d = await r.json().catch(() => ({})); throw new Error(d.hata || `Sunucu hatası (${r.status})`); }
      const blob = await r.blob();
      const ad = (r.headers.get("Content-Disposition") || "").match(/filename\*?=(?:UTF-8'')?"?([^";]+)/i);
      const a = document.createElement("a");
      a.href = URL.createObjectURL(blob);
      a.download = ad ? decodeURIComponent(ad[1]) : "kitap.zip";
      document.body.appendChild(a); a.click(); a.remove();
      setTimeout(() => URL.revokeObjectURL(a.href), 10000);
      $("dlNot").textContent = "İndirildi. ZIP'i aç, klasörü SD kartın kitaplar klasörüne kopyala.";
    } catch (e) { $("dlNot").textContent = "İndirilemedi: " + e.message; }
    finally { $("dl").disabled = false; }
  };

  // ─── önizleme okuyucu ───
  let pb = 0, pi = 0, oyn = false, zaman = null, hiz = 300, W = [];
  const orp = n => n <= 1 ? 0 : n <= 5 ? 1 : n <= 9 ? 2 : n <= 13 ? 3 : 4;
  const cumleSonu = r => r && r[0] === "W" && /[.!?…][”"’»)]*$/.test(r[1]);
  function secenekler() { $("pSec").innerHTML = K.bolumler.map((b, i) => `<option value="${i}">${esc(b.baslik)} · ${sayi(b.kelime)}</option>`).join(""); $("pSec").value = pb; }
  function onizlemeKur() { durdur(true); secenekler(); const i = K.bolumler.findIndex(b => !b.atla && b.kelime > 200); bolumSec(i < 0 ? 0 : i); }
  async function bolumSec(i) {
    durdur(true); pb = i; pi = 0; $("pSec").value = i;
    $("pB").textContent = K.bolumler[i].baslik; $("pHd").textContent = "";
    for (const e of $("pW").children) e.textContent = "";
    $("pK").textContent = "Yükleniyor…";
    if (!onbellek[i]) {
      const r = await fetch(`/api/is/${K.id}/bolum/${i}`);
      const d = await r.json();
      if (!r.ok) { $("pK").textContent = d.hata || "Bölüm alınamadı."; return; }
      onbellek[i] = d.kayit;
    }
    if (pb !== i) return;
    W = onbellek[i];
    while (pi < W.length && W[pi][0] !== "W") { if (W[pi][0] === "H") $("pHd").textContent = W[pi][1]; pi++; }
    ciz();
  }
  function ciz() {
    const r = W[pi]; if (!r) return;
    if (r[0] === "H") { $("pHd").textContent = r[1]; return; }
    if (r[0] === "S") { for (const e of $("pW").children) e.textContent = ""; return; }
    const w = r[1], kok = r[3], o = Math.min(orp(sadeHarf(w).length), w.length - 1);
    const parca = [w.slice(0, o), w[o], w.slice(o + 1)];
    let p = 0;
    const seg = s => { const a = p; p += s.length; if (!kok) return esc(s); const n = Math.max(0, Math.min(s.length, kok - a)); return `<b>${esc(s.slice(0, n))}</b><i>${esc(s.slice(n))}</i>`; };
    $("pW").style.fontSize = w.length > 14 ? "28px" : "";
    [0, 1, 2].forEach(j => $("pW").children[j].innerHTML = seg(parca[j]));
    $("pBar").style.width = (pi / W.length * 100) + "%";
    let kalan = 0; for (let j = pi; j < W.length; j++) if (W[j][0] === "W") kalan++;
    const b = K.bolumler[pb];
    $("pK").textContent = `${b.kisim ? b.kisim + " · " : ""}${Math.ceil(kalan / hiz)} dk kaldı`;
  }
  function adim() {
    const r = W[pi]; let ms = 60000 / hiz;
    ms *= r && r[0] === "W" ? r[2] : r && r[0] === "S" ? 4 : 0;
    pi++; if (pi >= W.length) { durdur(); return; }
    ciz(); zaman = setTimeout(adim, ms);
  }
  function oynat() { if (!W.length) return; oyn = true; $("pOy").textContent = "Durdur"; $("scr").classList.remove("dur"); $("pP").hidden = true; zaman = setTimeout(adim, 250); }
  function durdur(sessiz) {
    oyn = false; clearTimeout(zaman); $("pOy").textContent = "Oynat";
    if (sessiz || !W.length) { $("scr").classList.remove("dur"); $("pP").hidden = true; return; }
    let a = pi, z = pi;
    while (a > 0 && !cumleSonu(W[a - 1])) a--;
    while (z < W.length - 1 && !cumleSonu(W[z])) z++;
    const ba = Math.max(0, a - 40), bz = Math.min(W.length, z + 40);
    $("pP").innerHTML = W.slice(ba, bz).map((r, j) => {
      const n = ba + j;
      if (r[0] !== "W") return r[0] === "H" ? `<br><b>${esc(r[1])}</b><br>` : "<br>";
      const x = esc(r[1]);
      return n === pi ? `<mark>${x}</mark>` : n >= a && n <= z ? `<span class="s">${x}</span>` : x;
    }).join(" ");
    $("pP").hidden = false; $("scr").classList.add("dur");
  }
  $("pOy").onclick = () => oyn ? durdur() : oynat();
  $("pGr").onclick = () => { while (pi > 0 && !cumleSonu(W[pi - 1])) pi--; ciz(); if (!oyn) durdur(); };
  $("pHiz").oninput = e => { hiz = +e.target.value; $("pH").textContent = hiz + " k/dk"; };
  $("pSec").onchange = e => bolumSec(+e.target.value);
  addEventListener("keydown", e => {
    const a = document.activeElement;
    if (!K || $("res").hidden || (/INPUT|SELECT|TEXTAREA/.test(a.tagName) && a.type !== "range")) return;
    if (e.key === " ") { e.preventDefault(); $("pOy").click(); }
    if (e.key === "ArrowLeft") $("pGr").click();
    if (e.key === "ArrowUp" || e.key === "ArrowDown") {
      e.preventDefault();
      hiz = Math.max(150, Math.min(700, hiz + (e.key === "ArrowUp" ? 25 : -25)));
      $("pHiz").value = hiz; $("pH").textContent = hiz + " k/dk";
    }
  });
})();
