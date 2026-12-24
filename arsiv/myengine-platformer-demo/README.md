<div align="center">

# 🪙 MyEngine2D Platformer Demo

**Early coin-collecting platformer demo for MyEngine2D, the engine now called [CrowEngine](https://github.com/yunusemrecskn/crowengine).**

![MyEngine2D](https://img.shields.io/badge/MyEngine2D-b0413e?style=for-the-badge) ![2026](https://img.shields.io/badge/2026-2ea44f?style=for-the-badge)

</div>

---

> **MyEngine2D was renamed [CrowEngine](https://github.com/yunusemrecskn/crowengine).** This is an early test project kept for history; the current example games
> (Son Fener, Fener Mahzeni, Kristal Vadisi) are in the [engine repository](https://github.com/yunusemrecskn/crowengine/tree/gelistirme/templates).

## 📖 Overview

A small demo game used to test MyEngine2D: menu → level → game-over flow, animated coins, sounds and a Tiled map sample.

## ✨ Features

- Scenes: `Menu.json`, `Game.json`, `level1.json`, `GameOver.json`
- Sprite animation, music and sound effects
- `ornekler/` — Tiled map and shader showcase samples

## 🚀 Getting Started

```bash
# Made for an earlier engine version (MyEngine2D); not tested with CrowEngine 5.2.0.
```

## 📁 Project Structure

```text
myengine-platformer-demo/
├── ornekler/
│   ├── harita_onizleme.png
│   ├── ornek_harita.tmj
│   ├── shader_vitrini.json
│   └── tileset_ornek.png
├── Scripts/
│   ├── BoxScript.cpp
│   ├── CoinScript.cpp
│   ├── DeathZoneScript.cpp
│   ├── FollowCameraScript.cpp
│   ├── GameOverScript.cpp
│   ├── HudScript.cpp
│   ├── LevelScript.cpp
│   ├── MenuLogoScript.cpp
│   ├── MenuScript.cpp
│   ├── PauseScript.cpp
│   └── PlayerScript.cpp
├── shaders/
│   ├── buzlu_cam.shader
│   ├── cozulme.shader
│   ├── dalga.shader
│   ├── gri_ton.shader
│   ├── gurultu.png
│   ├── hologram.shader
│   ├── isi_titremesi.shader
│   ├── kontur.shader
│   ├── salinim.shader
│   ├── sok_dalgasi.shader
│   ├── su.shader
│   └── vurus_parlamasi.shader
├── .clangd
├── arial.ttf
├── coin.wav
├── coin_spin.png
├── container.jpg
├── Game.json
├── game_music.wav
├── GameOver.json
├── hero_walk.png
├── hit.wav
├── jump.wav
└── … (10 more)
```

## 🎓 Context

Graduation project test content, 2026.

---

<div align="center">

Made by **[Yunus Emre Coşkun](https://github.com/yunusemrecskn)** · Computer Engineering @ Fatih Sultan Mehmet Vakıf University

</div>
