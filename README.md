# MiniTela — imagens e GIFs do computador

Interface para a MiniTela USB `0324:0324` do Positivo Vision R15M e extensão
para o aplicativo original MiniTela 1.0.20 no Linux.

**Imagens:** escolha fotos do computador para três posições na aba Imagens.
**GIFs:** escolha um `.gif` animado na aba GIFs, confira a prévia e envie.
No dispositivo físico, a animação ocupa a primeira posição da página Imagens;
as posições 2 e 3 ficam preservadas. A galeria original do fabricante continua
separada na integração GTK.

## Estado da compatibilidade

| Plataforma | Implementação | Validação disponível |
|---|---|---|
| Omarchy/Arch, aplicativo 1.0.20 | Extensão GTK + Wine, botões e seletores | Interface real e compilação exercitadas localmente |
| Linux: Debian/Ubuntu, Fedora, openSUSE e outras | App Python/Tk, pySerial, FFmpeg e Wine | Código portável; instalação e USB nessas distribuições ainda não validados |
| Windows 11 | App Python/Tk, COM via pySerial, compilador nativo | Preparado; execução e USB em Windows ainda precisam de teste |

Os testes de CI para Windows/Linux estão preparados em `.github/workflows/test.yml`.
Eles só serão executados no GitHub depois de publicar o repositório. Nenhuma
certificação de compatibilidade é alegada. A interface portável cobre imagens e
GIFs; notificações, clima e WhatsApp pertencem ao aplicativo original.

## Pré-requisitos

Python 3.11+, Tk, Pillow, pySerial, `ffmpeg` e `ffprobe` no PATH.
No Linux, Wine também é necessário para o compilador original do fabricante.
No Windows, o compilador PE é executado diretamente.

- Debian/Ubuntu: `sudo apt install python3 python3-venv python3-tk ffmpeg wine`
- Arch/Omarchy: `sudo pacman -S python python-pip tk ffmpeg wine`
- Fedora: `sudo dnf install python3 python3-tkinter python3-pip wine`; instale
  FFmpeg/FFprobe pelos repositórios habilitados da distribuição.
- openSUSE: instale `python3`, o pacote Tk correspondente, `ffmpeg` e `wine`
  pelos repositórios habilitados; os nomes variam por versão.
- Windows 11: instale Python do python.org com Tcl/Tk e o launcher `py`, e
  disponibilize `ffmpeg.exe` e `ffprobe.exe` no PATH.

O instalador cria um ambiente virtual e instala Pillow e pySerial. Esses comandos
são orientações; o instalador não modifica repositórios do sistema.

## Instalação portável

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

## Recursos do fabricante, fornecidos separadamente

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

## Integração no aplicativo original Linux

Requer aplicativo 1.0.20 instalado em `/usr/share/minitela`, dependências GTK 3,
compilador C e pkg-config. Encerre a instância anterior antes da primeira migração
para o serviço (por exemplo, `pkill -u "$(id -u)" -x minitela` fora de transferências).
Esta extensão usa LD_PRELOAD e é específica do Linux;
a interface Python/Tk é a alternativa para Windows.

```sh
./linux/install-integration.sh
python3 configure.py --resources /usr/share/minitela/resources --ide /caminho/IDE_utils
```

Abra **Minitela** pelo menu. **Personalizar Imagens → Carregar novas imagens →
Escolher imagem 1/2/3** abre os seletores. **Personalizar GIFs → Escolher GIF do
computador…** abre diretamente o seletor de GIFs. Existe também o botão
**Personalizar GIF…** no topo da galeria original.

A extensão redireciona os arquivos usados pelo envio original para o ACF compilado
na pasta pessoal. Em sistemas sem `dpkg-query`, o executável original pode exigir
um pacote de compatibilidade; o lançador inclui o diretório usado pela adaptação
Arch, quando presente. O instalador não converte pacotes Debian nem instala o app
original em outras distribuições.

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

## Limites e testes

GIFs de até 50 MB; resultado normalizado para 240×240, até 5 segundos a 6 quadros/s,
com proporção preservada. O ACF precisa de checksum válido e tamanho de até 4 MB.
Cancelamentos e erros de preparação preservam o ACF anterior. A preparação roda
fora do fluxo da interface. Não desconecte o dispositivo durante uma transferência.

```sh
python -m unittest discover -s tests -v
```

No Linux sem display, use `xvfb-run -a` para testes Tk. Os testes automáticos não
precisam de dispositivo e não escrevem na flash. O teste `linux/test-user-flow.cpp`
exercita seletores reais GTK no aplicativo original, com emissor USB isolado;
defina `MINITELA_TEST_GIF` e um `XDG_DATA_HOME` temporário configurado.

Veja `VALIDACAO.md` para o registro desta preparação.

## Créditos e licença

Base de protocolo, compilação e codec: [Caio Imperial / minitela-r15](https://github.com/caio-imperial/minitela-r15), MIT.
O aviso original está preservado em LICENSE. As alterações e novos arquivos deste
pacote também são disponibilizados sob MIT. Recursos proprietários permanecem
sujeitos às licenças dos seus titulares.

Referências de implementação: [portas USB/COM em pySerial](https://pyserial.readthedocs.io/en/latest/tools.html)
e [seletores de arquivo do Python](https://docs.python.org/3/library/dialog.html).
