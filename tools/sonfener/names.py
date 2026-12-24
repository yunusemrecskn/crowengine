"""Son Fener nesne adları: üretici kodundaki ASCII kimlik → sahnede görünen ad.

Üreticiler nesneleri kısa ASCII kimliklerle kurar ("Kivilcim12", "Kopru1_Tahta3");
sahneye yazılmadan önce bu tablo onları Türkçe harfli, okunur adlara çevirir
("Kıvılcım 12", "Tahta 3"). Adlar editörün kendi numaralandırmasıyla aynı
biçimdedir ("Coin" → "Coin 2"). Script'ler find()/findChild() ile buradaki
GÖRÜNEN adları kullanır.

Ad değiştirilince ona adla başvuran alanlar da çevrilir: eklem bağlantısı
(Joint.connectedTo), animasyon izinin hedefi, kameranın takip ettiği ad ve
script özellikleri (chain, door).
"""
import re

# Sabit adlar (numarasız). Tabloda olmayan ad olduğu gibi kalır.
FIXED = {
    "ArkaPlan": "Arka Plan",
    "ArkaPlanUzak": "Arka Plan (Uzak)",
    "ArkaPlanYakin": "Arka Plan (Yakın)",
    "ArkaDuvar": "Arka Duvar",
    "Sus": "Süs",
    "Mesale": "Meşale",
    "Mesaleler": "Meşaleler",
    "Kivilcim": "Kıvılcım",
    "Kivilcimlar": "Kıvılcımlar",
    "Dusmanlar": "Düşmanlar",
    "Golge": "Gölge",
    "Bocek": "Böcek",
    "Ipuclari": "İpuçları",
    "Player": "Oyuncu",
    "Bekci": "Bekçi",
    "Gorsel": "Görsel",
    "Atki": "Atkı",
    "Iz": "İz",
    "Gozler": "Gözler",
    "Isik": "Işık",
    "IsikTasi": "Işık Taşı",
    "KristalIsik": "Kristal Işık",
    "Kor": "Kor",
    "Sandik": "Sandık",
    "DusenPlatform": "Düşen Platform",
    "YukselenLav": "Yükselen Lav",
    "Seviye": "Seviye",
    "Bulmaca": "Bulmaca",
    "Zincir": "Zincir",
    "Gulle": "Gülle",
    # Arayüz
    "HUD": "Gösterge",
    "AlevKutu": "Alev Kutusu",
    "KivilcimKutu": "Kıvılcım Kutusu",
    "KivilcimSimge": "Kıvılcım Simgesi",
    "KivilcimSayi": "Kıvılcım Sayısı",
    "BolumAdi": "Bölüm Adı",
    "BolumAlt": "Bölüm Alt Yazısı",
    "Bildirim": "Bildirim",
    "Perde": "Perde",
    "SonucPanel": "Sonuç Paneli",
    "SonucKutu": "Sonuç Kutusu",
    "SonucBaslik": "Sonuç Başlığı",
    "SonucSure": "Sonuç Süresi",
    "SonucKivilcim": "Sonuç Kıvılcımı",
    "SonucOlum": "Sonuç Ölümü",
    "SonucDevam": "Devam Düğmesi",
    "Baslik": "Başlık",
    "AltBaslik": "Alt Başlık",
    "MenuPanel": "Menü Paneli",
    "MenuYonetici": "Menü Yöneticisi",
    "Kontroller": "Kontroller",
    "BtnYeni": "Yeni Oyun Düğmesi",
    "BtnDevam": "Devam Düğmesi",
    "BtnAyarlar": "Ayarlar Düğmesi",
    "BtnCikis": "Çıkış Düğmesi",
    "BtnGeri": "Geri Düğmesi",
    "BtnDil": "Dil Düğmesi",
    "BtnMenu": "Menü Düğmesi",
    "BtnBastan": "Baştan Başla Düğmesi",
    "BtnSonMenu": "Menüye Dön Düğmesi",
    "AyarPanel": "Ayar Paneli",
    "AyarKutu": "Ayar Kutusu",
    "AyarBaslik": "Ayar Başlığı",
    "AyarSesYazi": "Ses Yazısı",
    "AyarMuzikYazi": "Müzik Yazısı",
    "SliderSes": "Ses Kaydırıcısı",
    "SliderMuzik": "Müzik Kaydırıcısı",
    "CheckSarsinti": "Sarsıntı Kutusu",
    "DuraklatPanel": "Duraklatma Paneli",
    "DuraklatKutu": "Duraklatma Kutusu",
    "DuraklatBaslik": "Duraklatma Başlığı",
    "DuraklatYonetici": "Duraklatma Yöneticisi",
    "Karartma": "Karartma",
    "SonPanel": "Son Paneli",
    "SonKutu": "Son Kutusu",
    "SonYazi": "Son Yazısı",
    "SonAlt": "Son Alt Yazısı",
    "SonSure": "Son Süresi",
    "SonKivilcim": "Son Kıvılcımı",
    "SonOlum": "Son Ölümü",
    "SonYonetici": "Son Yöneticisi",
}

# Numaralı adların kökü: "Kivilcim12" → "Kıvılcım 12".
STEMS = {
    "Kivilcim": "Kıvılcım", "Mesale": "Meşale", "Golge": "Gölge", "Bocek": "Böcek",
    "Ipucu": "İpucu", "Isik": "Işık", "KristalIsik": "Kristal Işık", "Kapi": "Kapı",
    "Sandik": "Sandık", "Sarkac": "Sarkaç", "Asansor": "Asansör", "Kopru": "Köprü",
    "DusenPlatform": "Düşen Platform", "Gozler": "Gözler", "Alev": "Alev", "Toz": "Toz",
    "Huzme": "Huzme", "Kor": "Kor", "Diken": "Diken", "Plaka": "Plaka", "Raf": "Raf",
    "Su": "Su", "Yay": "Yay", "Lav": "Lav", "Tetik": "Tetik",
}

_NUMBERED = re.compile(r"^([A-Za-z]+?)(\d+)$")
_FLAME_FULL = re.compile(r"^Alev(\d+)Dolu$")
_BRIDGE = re.compile(r"^Kopru\d+_(Tahta(\d+)|Sol|Sag|Halat)$")


def display(name):
    """Üreticinin ASCII kimliğini sahnede görünen ada çevirir."""
    if name in FIXED:
        return FIXED[name]
    m = _FLAME_FULL.match(name)
    if m:
        return f"Alev {m.group(1)} Dolu"
    m = _BRIDGE.match(name)
    if m:
        if m.group(2):
            return f"Tahta {m.group(2)}"
        return {"Sol": "Sol Ayak", "Sag": "Sağ Ayak", "Halat": "Halat"}[m.group(1)]
    m = _NUMBERED.match(name)
    if m and m.group(1) in STEMS:
        return f"{STEMS[m.group(1)]} {m.group(2)}"
    return name


def rename_doc(doc):
    """Sahne ya da prefab belgesindeki adları ve adla yapılan başvuruları çevirir."""
    def walk(o):
        if isinstance(o, dict):
            tag = o.get("Tag")
            if isinstance(tag, dict) and isinstance(tag.get("name"), str):
                tag["name"] = display(tag["name"])
            joint = o.get("Joint")
            if isinstance(joint, dict) and joint.get("connectedTo"):
                joint["connectedTo"] = display(joint["connectedTo"])
            cam = o.get("Camera")
            if isinstance(cam, dict) and cam.get("followTag"):
                cam["followTag"] = display(cam["followTag"])
            script = o.get("Script")
            scripts = script if isinstance(script, list) else [script]
            for s in scripts:
                props = s.get("properties") if isinstance(s, dict) else None
                if isinstance(props, dict):
                    if isinstance(props.get("chain"), str):
                        props["chain"] = ",".join(display(p.strip()) for p in props["chain"].split(",") if p.strip())
                    if isinstance(props.get("door"), str):
                        props["door"] = display(props["door"])
            anim = o.get("AnimationPlayer")
            if isinstance(anim, dict):
                for clip in anim.get("animations", []):
                    for track in clip.get("tracks", []):
                        if isinstance(track.get("target"), str) and track["target"]:
                            track["target"] = "/".join(display(p) for p in track["target"].split("/"))
            for v in o.values():
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk(doc)
    return doc
