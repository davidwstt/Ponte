<div align="center">

<img src="icon.jpg" alt="Ponte" width="140">

# Ponte

### Pull files from your PC to the Nintendo Switch, and install them

[![License](https://img.shields.io/badge/license-GPL--3.0-2b6cb0?style=for-the-badge)](LICENSE)
![Platform](https://img.shields.io/badge/Nintendo%20Switch-homebrew-e60012?style=for-the-badge)

<a href="https://davidwstt.github.io/Ponte/"><img src="https://img.shields.io/badge/%E2%96%B6%20%20OPEN%20THE%20INSTALLER-111111?style=for-the-badge&labelColor=0a66c2" alt="Open the installer" height="44"></a>
&nbsp;
<a href="https://www.youtube.com/@Davidwstt"><img src="https://img.shields.io/badge/YouTube-@Davidwstt-FF0000?style=for-the-badge&logo=youtube&logoColor=white" alt="YouTube @Davidwstt" height="44"></a>

**🇬🇧 English** · [🇧🇷 Português](#-português)

</div>

---

![Screen](tela-en.png)

- **.zip**: extracted straight to the SD card. **.nro**: goes to `switch/`. **.nsp** without a ticket: installed on the console.
- If the network drops or the app closes, it continues from the same point.
- Files over 4 GB on FAT32 cards.
- Downloads over 4 connections at once (needs FTP Everything 1.1 or newer) and shows whether the Wi-Fi or the SD card is limiting the speed.
- Updates itself: when it opens it reads `versao.txt` from this project's site over HTTPS. If there is a newer version it asks first, checks the SHA-256 and only then replaces itself. It sends none of your data.
- Hides the PC address by default (**ZR** shows it) and refreshes the file list by itself when the folder changes on the PC.
- Never replaces your files without asking.
- Languages: English, Portuguese (Brazil), Spanish, Chinese and Japanese (**ZL** switches on the first screen).

**On the PC you need [FTP Everything](https://davidwstt.github.io/FTP-Everything/).**

> [!NOTE]
> New version: it passes its automatic tests on a PC, but it has had little testing on real consoles. NSP installing was tested only with a simulated console.

> [!IMPORTANT]
> Needs a Switch that already runs homebrew. No games or keys are included, and it does not bypass any protection: NSPs with tickets are refused. Use it only with your own files. Not affiliated with Nintendo.

**Build:** devkitPro with devkitA64, libnx and switch-curl, then `make`. `python test/versao.py` writes `versao.txt` for a release.

## 🙏 Credits

A project by **[Davidwstt](https://www.youtube.com/@Davidwstt)**, made with lots of AI and faith. 🤖🙏 **[Subscribe to the channel!](https://www.youtube.com/@Davidwstt)**

Third-party code: [LICENCAS.txt](LICENCAS.txt) (miniz, stb_truetype, libnx, curl, zlib).

---

## 🇧🇷 Português

![Tela](tela-pt.png)

- **.zip**: extrai direto no cartão SD. **.nro**: vai para `switch/`. **.nsp** sem ticket: instala no console.
- Se a rede cair ou o app fechar, continua do mesmo ponto.
- Arquivos com mais de 4 GB em cartão FAT32.
- Baixa por 4 conexões ao mesmo tempo (precisa do FTP Everything 1.1 ou mais novo) e mostra se quem segura é o Wi-Fi ou o cartão SD.
- Se atualiza sozinho: ao abrir, lê o `versao.txt` do site deste projeto por HTTPS. Se tiver versão nova, pergunta antes, confere o SHA-256 e só então troca. Não envia nada seu.
- Já vem com o endereço do PC escondido (**ZR** mostra) e atualiza a lista sozinho quando a pasta muda no PC.
- Nunca troca um arquivo seu sem perguntar.
- Idiomas: português, inglês, espanhol, chinês e japonês (**ZL** troca na primeira tela).

**No PC você precisa do [FTP Everything](https://davidwstt.github.io/FTP-Everything/).**

> [!NOTE]
> Versão nova: passa nos testes automáticos no PC, mas foi pouco testada em consoles de verdade. Instalar NSP só foi testado com um console simulado.

> [!IMPORTANT]
> Precisa de um Switch que já roda homebrew. Não vem com jogos nem chaves e não quebra nenhuma proteção: NSP com ticket é recusado. Use só com arquivos seus. Sem ligação com a Nintendo.

## 🙏 Créditos

Um projeto de **[Davidwstt](https://www.youtube.com/@Davidwstt)**, feito com muita IA e fé. 🤖🙏 **[Se inscreva no canal!](https://www.youtube.com/@Davidwstt)**
