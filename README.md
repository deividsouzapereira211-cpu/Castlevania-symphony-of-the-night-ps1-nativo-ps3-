# PS3-Moonlight-Build  (SotN nativo no PS3: build de teste v3)

Recompila o `SLUS_000.67` do **seu** disco de Castlevania SotN para C++ e roda no PS3 por um runtime que imita o hardware do PS1.
O disco e o codigo recompilado ficam so no seu computador/PS3 (o `.gitignore` ja impede de subir para o GitHub).

## 1) Ferramentas do PS3 (Codespace novo)
```bash
docker pull ghcr.io/altps3/ps3dev:latest
```

## 2) Extrair os arquivos da ISO (.bin.ecm, .bin ou .iso)
```bash
python3 tools/extract_disc.py SotN.bin.ecm disc
ls disc            # tem que aparecer SLUS_000.67, BIN/, ST/ ...
```
(o `.ecm` precisa estar no Codespace; se `ecm2bin` reclamar do formato, use o programa `unecm` e passe o `.bin`)

## 3) Recompilar o executavel do jogo
```bash
python3 tools/psxrecomp.py ps1rt --exe disc/SLUS_000.67
```
Mostra quantas funcoes achou. Gera `ps1rt/source/exe_gen_*.cpp`.

## 4) Compilar para PS3
```bash
docker run --rm -v "$PWD":/build -w /build/ps1rt ghcr.io/altps3/ps3dev:latest make
```
Se reclamar "Please set PSL1GHT": acrescente `-e PSL1GHT=/usr/local/ps3dev` (e `-e PS3DEV=/usr/local/ps3dev`).
A compilacao dos `exe_gen_*.cpp` pode demorar alguns minutos.

## 5) Rodar no PS3
Coloque o `ps1rt.self` como voce ja fazia e copie a pasta `disc/` para o `USRDIR` do app:
`/dev_hdd0/game/PS1RT0001/USRDIR/disc/SLUS_000.67`  (tambem acha em `/dev_usb000/ps1rt/disc/` ou ao lado do executavel).

- Faixa no topo da tela: **verde** = rodando, **vermelha** = parou.
- Sai com SELECT + START juntos.
- Depois do teste, pegue o arquivo **`ps1rt.log`** (na mesma pasta do `disc/`) e me mande: ele diz o que o jogo pediu e ainda nao existe
  (BIOS, GTE, CD-ROM, enderecos sem codigo, onde travou).
- Sem a pasta `disc/`, o app roda o autoteste antigo (20 quadrados verdes) para provar que o PS3 continua ok.

## Testes no PC (sem PS3)
```bash
bash tests/run_host_tests.sh
```

## O que ja existe / o que falta
Existe: carga do EXE, recompilacao com delay slots/unaligned/mult/div, I/O basico (GPU GP0/GP1, DMA, I_STAT, timers), BIOS parcial
(memcpy/memset/strcmp..., setjmp/longjmp, pad), GTE so como registradores, log de tudo que falta.
Falta (vem do log): CD-ROM (carregar DRA.BIN e overlays), interrupcoes de vblank para callbacks, GTE de verdade, SPU/audio, overlays.

Rascunhos antigos que nao compilavam estao em `attic/`.
