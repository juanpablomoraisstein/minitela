# MiniTela — app para a telinha do Positivo Vision R15M

Extensão para o aplicativo **MiniTela 1.0.20** no Linux, que controla a telinha USB
de 240 × 240 (`0324:0324`) do notebook Positivo Vision R15M. Ela renova a janela do
aplicativo e acrescenta imagens do computador, GIFs, vídeos e rotação automática de
imagens. A interface exibida na própria telinha não é alterada.

<p align="center">
  <a href="#instalar-agora"><img alt="INSTALAR AGORA" src="https://img.shields.io/badge/INSTALAR%20AGORA-Linux-00B8E4?style=for-the-badge"></a>
</p>

![Janela do MiniTela com a página Imagens e a rotação automática](docs/imagens.png)

## O que faz

| Recurso | Como funciona |
|---|---|
| **Janela renovada** | Barra lateral com as telas, prévia da telinha no centro e painel de ações ao lado. O tamanho acompanha a resolução e a densidade do monitor (DPI) e a janela pode ser redimensionada. |
| **Imagens** | Três fotos do computador nas posições 1, 2 e 3 da página Imagens. As setas da prévia alternam entre elas na telinha. |
| **GIFs** | Qualquer `.gif` animado de até 50 MB, com prévia antes do envio. A galeria original de 21 GIFs continua disponível. |
| **Vídeos** | MP4, MKV, WebM, MOV, AVI e outros formatos lidos pelo FFmpeg, até 50 MB. A conversão roda em segundo plano e mostra uma prévia antes do envio. |
| **Rotação automática** | Lista de imagens com miniaturas que se revezam a cada 5, 10, 15, 20, 30, 40 ou 50 minutos, ou 1 hora. Botões Iniciar/Pausar, Anterior e Próxima; a imagem na telinha fica marcada. |
| **Telas originais** | WhatsApp, Notas, Monitor do sistema, Clima, brilho e rolagem automática das telas continuam iguais ao aplicativo original. |

![Página Vídeos com a prévia convertida](docs/videos.png)

<sub>Vídeo de exemplo: *Big Buck Bunny* © Blender Foundation, CC BY 3.0.</sub>

### Limites da telinha

A MiniTela **não reproduz vídeo**: ela exibe imagens fixas e uma animação GIF guardadas
em uma área de 4 MB da memória do aparelho. Por isso:

- GIFs e vídeos são convertidos para 240 × 240, a 6 quadros por segundo, até 5 segundos
  (30 quadros), mantendo a proporção. Faltando espaço, os GIFs ganham margens brancas e
  os vídeos, faixas pretas. O som é descartado, partes transparentes ficam brancas e o
  restante do trecho é cortado, com aviso.
- A animação ocupa a posição 1 da página Imagens; as posições 2 e 3 continuam com fotos.
- **Rotação com até 3 imagens:** as três ficam gravadas no aparelho e cada troca é só um
  comando de página, instantâneo e sem gravação.
- **Rotação com mais de 3 imagens:** a cada três trocas o aplicativo grava um novo grupo de
  três imagens (cerca de 40 s, com a tela de envio do fabricante). Durante a gravação, a
  janela fica bloqueada pela tela de envio, como em qualquer envio do aplicativo original.
- Uma gravação de cada vez: GIF, vídeo, imagens e rotação esperam o envio anterior terminar.
- A rotação usa as três posições de Imagens e substitui as imagens fixas e o GIF.

## Requisitos

- Linux com o **aplicativo original MiniTela 1.0.20** instalado em `/usr/share/minitela`
  (pacote do fabricante que acompanha o notebook; este repositório não o distribui).
- Compilador C, `pkg-config` e GTK 3 com cabeçalhos de desenvolvimento.
- Python 3 com Pillow, `ffmpeg`/`ffprobe` e Wine, que executa o compilador de telas do fabricante.
- Opcional: systemd/logind e PyGObject para reconectar sozinho após suspensão ou ao religar o USB.

| Distribuição | Comando |
|---|---|
| Arch / Omarchy | `sudo pacman -S --needed base-devel gtk3 python-pillow python-gobject ffmpeg wine` |
| Debian / Ubuntu | `sudo apt install build-essential pkg-config libgtk-3-dev python3-pil python3-gi ffmpeg wine` |
| Fedora | `sudo dnf install gcc pkgconf-pkg-config gtk3-devel python3-pillow python3-gobject wine` (FFmpeg pelo RPM Fusion) |

Os comandos de Debian/Ubuntu e Fedora são referência: a instalação completa foi testada só no Arch/Omarchy.

## Instalar agora

Testado no Omarchy/Arch com o aplicativo 1.0.20 e uma pasta pessoal vazia (veja
[VALIDACAO.md](VALIDACAO.md)).

**1. Baixe o projeto**

```sh
git clone https://github.com/juanpablomoraisstein/minitela.git
cd minitela
```

Sem Git: baixe o [ZIP do projeto](https://github.com/juanpablomoraisstein/minitela/archive/refs/heads/main.zip),
extraia e entre na pasta `minitela-main`.

**2. Feche o aplicativo original** (fora de uma transferência)

```sh
pkill -u "$(id -u)" -x minitela
```

**3. Instale a extensão**

```sh
./linux/install-integration.sh
```

O script compila a extensão e copia os arquivos para `~/.local/share/minitela-images`.
Também instala o atalho **Minitela** e, se houver systemd, o serviço `minitela.service`.

**4. Aponte os recursos do fabricante** (uma vez)

O compilador de telas (`IDE_utils`) vem dentro do AppImage instalado com o aplicativo:

```sh
cd /tmp && /usr/share/minitela/resources/MiniPanel-0.1.6.AppImage --appimage-extract >/dev/null
cd - && python3 configure.py --resources /usr/share/minitela/resources --ide /tmp/squashfs-root/resources/IDE_utils
```

**5. Abra Minitela pelo menu** (ou execute `minitela-positivo`).

Para atualizar, rode `git pull` e repita o passo 3.

## Como usar

- **Imagens → Escolher imagens…** abre a janela original com *Escolher imagem 1/2/3*.
  **Enviar** grava as três na telinha.
- **GIFs → Escolher GIF…** abre o seletor, mostra a prévia e envia.
  **Abrir galeria** mostra os GIFs do fabricante.
- **Vídeos → Escolher vídeo…** converte o vídeo e mostra a prévia animada.
  **Enviar para a MiniTela** grava a animação.
- **Imagens → Rotação automática:**
  1. **Adicionar imagens…** aceita várias de uma vez. Cada imagem vira uma cópia
     ajustada em `~/.local/share/minitela-images/slideshow`.
  2. Escolha o intervalo em **Trocar a cada**.
  3. Use **Iniciar**. **−** remove uma imagem da lista e **Pausar** interrompe.

  A lista, o intervalo e o estado são salvos e continuam depois de reiniciar o
  computador. O horário da próxima troca é contado pelo relógio do sistema, então o
  intervalo não acumula atraso em longos períodos.
- Ligue a chave ao lado de cada tela que deve aparecer na telinha.

### Problemas comuns

| Mensagem | O que fazer |
|---|---|
| “O vídeo tem 55,7 MB; o limite é 50 MB.” | Corte ou comprima o vídeo antes. |
| “O arquivo não contém imagem em movimento.” | O arquivo só tem áudio. |
| “Este arquivo é uma imagem parada” | Use a página Imagens. |
| “Formato não reconhecido ou arquivo corrompido.” | O FFmpeg não conseguiu ler o arquivo. |
| “A MiniTela não iniciou a transferência.” | Confira o cabo/porta USB e tente de novo. |
| Janela grande ou pequena demais | Defina `MINITELA_UI_SCALE` (0,5 a 4), por exemplo `MINITELA_UI_SCALE=1.25 minitela-positivo`. |

Para voltar à janela original do fabricante sem desinstalar, abra com
`MINITELA_CLASSIC_UI=1 minitela-positivo`.

## Fechar, minimizar e reiniciar

Na integração GTK, fechar a janela oculta a interface e mantém o processo original
atualizando a tela. Abra Minitela pelo menu para mostrar a mesma instância.

A página selecionada, a posição manual da imagem e as opções de rolagem são salvas
em `minitela-images/display.ini` na pasta de dados do usuário. Na primeira
migração, o padrão é Imagens, posição 1. Um GIF personalizado enviado pela aba GIFs
usa esse mesmo padrão, pois ocupa a primeira posição de Imagens na tela física.
A seleção é restaurada ao iniciar, sem abrir a janela e sem regravar a textura.

Em Linux com systemd/logind e PyGObject no Python do sistema, o instalador da
integração também configura `minitela.service`. Ele aguarda o dispositivo, encerra
a conexão antes da suspensão e inicia novamente após o retorno, restaurando a
página. Também recupera desconexões USB e encerramentos inesperados. Dependências
GI usuais: `python-gobject` no Arch, `python3-gi` no Debian/Ubuntu e `python3-gobject`
no Fedora. Essa supervisão é específica da integração Linux.

Para encerrar deliberadamente, use `minitela-positivo --stop` ou
`systemctl --user stop minitela.service`. O atalho inicia o serviço novamente.
Sem systemd/logind/GI, a extensão ainda restaura a seleção quando o app inicia,
mas a reconexão após suspensão depende do ambiente.
Na interface portável, fechar/minimizar mantém a janela na barra de tarefas;
**Encerrar aplicativo** encerra o programa.

`--autostart` no instalador portável inicia o aplicativo no próximo login.
Na integração GTK, o serviço e a entrada de autostart são configurados pelo
instalador quando as dependências de supervisão estão disponíveis.
Fotos, GIF selecionado e ACF são salvos no perfil. O programa não regrava a flash
automaticamente no login. O comportamento da tela durante desligamento depende
da alimentação e do firmware; não é possível manter o programa executando com o
computador desligado.

## USB

Feche outros aplicativos que utilizem a mesma MiniTela antes de usar a interface
portável. A descoberta usa VID/PID, não escolhe qualquer porta COM/ttyACM.
Com vários dispositivos iguais conectados, a interface recusa seleção ambígua.

No Linux, conceda acesso ao dispositivo específico. Exemplo para sessões locais
com systemd/logind, em `/etc/udev/rules.d/70-minitela.rules`:

```udev
SUBSYSTEM=="tty", ATTRS{idVendor}=="0324", ATTRS{idProduct}=="0324", TAG+="uaccess"
```

Recarregue as regras e reconecte o dispositivo. Não use permissões globais 0666 em
todas as portas. No Windows, confira se a interface CDC aparece nas portas COM.

## Compatibilidade

| Plataforma | Implementação | Validação |
|---|---|---|
| Omarchy/Arch, Hyprland (XWayland), app 1.0.20 | Extensão GTK (`linux/`) | Interface, conversões e envios físicos testados (veja VALIDACAO.md) |
| Debian/Ubuntu, Fedora e outras com o app 1.0.20 | Extensão GTK | Compilação e testes verificados no CI do GitHub (Ubuntu); uso real não testado |
| Windows 11 e Linux sem o app original | App portátil Python/Tk (imagens e GIFs) | Preparado; sem teste físico nesses sistemas |

A interface nova, os vídeos e a rotação automática existem apenas na extensão Linux.

## App portátil (Windows e Linux sem o aplicativo original)

Interface Python/Tk independente, apenas para imagens e GIFs. Requer Python 3.11+, Tk,
Pillow, pySerial, `ffmpeg`/`ffprobe`, Wine no Linux e os recursos do fabricante descritos abaixo.

### Instalação portável

Linux:

```sh
./install-linux.sh --autostart
```

Windows PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -Autostart
```

Omita a opção de autostart se não desejar iniciar no login. Os arquivos ficam em
`$XDG_DATA_HOME/minitela-app` (padrão `~/.local/share/minitela-app`) no Linux e
`%LOCALAPPDATA%\MiniTela\minitela-app` no Windows. No Linux, abra
**MiniTela Imagens e GIFs** pelo menu. No Windows, abra `MiniTela.cmd` da pasta
instalada. O instalador imprime o caminho exato.

### Recursos do fabricante, fornecidos separadamente

Este repositório NÃO inclui o aplicativo original, imagens, GIFs, firmware,
compilador, DLLs nem projetos proprietários. Obtenha esses arquivos pela sua
instalação/licença original. A configuração requer:

- `resources/ACF/file.zip`, projeto com os três slots conhecidos;
- `resources/gifs_imagens/img1.jpg`, `img2.jpg` e `img3.jpg`;
- pasta `IDE_utils` completa, contendo `Gen/AHMISimGenDemo_og.exe` e suas DLLs.

No Linux, a pasta IDE_utils pode ser obtida do AppImage original, quando fornecido:

```sh
./MiniPanel-0.1.6.AppImage --appimage-extract
# IDE_utils está em squashfs-root/resources/IDE_utils
```

Depois de instalar, execute com o Python do ambiente instalado:

```sh
~/.local/share/minitela-app/.venv/bin/python \
  ~/.local/share/minitela-app/configure.py \
  --resources /caminho/resources --ide /caminho/IDE_utils
```

No Windows, use os caminhos correspondentes em `%LOCALAPPDATA%\MiniTela\minitela-app`,
com `.venv\Scripts\python.exe`. `configure.py` verifica os arquivos e nomes dos
slots, copia o IDE para o workspace e salva os caminhos em `settings.json`.
Isso não prova que outro firmware seja compatível: a validação física é específica
do modelo e dos recursos usados. Não utilize um projeto-base de outro dispositivo.

## Testes

Testes automáticos, sem dispositivo e sem gravar a flash:

```sh
python3 -m unittest discover -s tests -v          # protocolo, app portátil, conversão de GIF/vídeo
cc -o /tmp/t linux/test-slideshow.c linux/slideshow.c $(pkg-config --cflags --libs glib-2.0) && /tmp/t
cc -o /tmp/u linux/test-ui.c linux/images.c linux/ui.c linux/media.c linux/slideshow.c \
   $(pkg-config --cflags --libs gtk+-3.0) -ldl -lm && /tmp/u   # escala para 11 telas simuladas
```

`MINITELA_UI_SCALE=1.25 /tmp/u --live` abre o layout real em uma escala.
`MINITELA_SLIDESHOW_TIME_SCALE=60` acelera os intervalos da rotação 60 vezes, para
testes. Os testes GTK em `linux/test*.cpp` exercitam a interface original com o envio
USB isolado. Os testes físicos e os resultados estão em [VALIDACAO.md](VALIDACAO.md).

## Créditos e licença

Base de protocolo, compilação e codec: [Caio Imperial / minitela-r15](https://github.com/caio-imperial/minitela-r15), MIT.
O aviso original está preservado em LICENSE. As alterações e novos arquivos deste
pacote também são disponibilizados sob MIT. Recursos proprietários permanecem
sujeitos às licenças dos seus titulares.

Referências de implementação: [portas USB/COM em pySerial](https://pyserial.readthedocs.io/en/latest/tools.html)
e [seletores de arquivo do Python](https://docs.python.org/3/library/dialog.html).
