# Registro de validação

## Atualização da janela, vídeos e rotação — 20/12/2026

Máquina: Omarchy/Arch, Hyprland/Wayland com XWayland (`force_zero_scaling`), monitor
1920 × 1080 de 340 mm (143 dpi, escala 1,5), MiniTela 1.0.20, USB `0324:0324` conectado.

### Testes de software (sem gravar a flash)

| Área | O que foi verificado | Resultado |
|---|---|---|
| A. Interface | Escala calculada para 11 telas simuladas: 1366×768, Full HD 15,6" e 24", QHD 27", 4K, 1024×768, 800×600, tamanho físico desconhecido e valores forçados (`linux/test-ui.c`). | Passou |
| A. Interface | Layout real do fabricante com a extensão nas escalas 1,0, 1,25, 1,5 e 2,0. Os 23 controles originais continuam dentro da janela, os tamanhos são proporcionais e as 7 páginas cabem na área útil (a 2,0, forçada, a janela é limitada à tela). | Passou |
| A. Interface | Fluxo GTK completo nos dois modos (janela nova e `MINITELA_CLASSIC_UI=1`): três seletores de imagem, GIF com prévia, compilação, envio isolado, fechar/reabrir. Também restauração de página, prévia de GIF e importação (`linux/test*.cpp`). | Passou |
| C. GIF | 10 testes de conversão (`tests/test_media.py`) com cores por quadro: ordem, velocidade (4, 20 e 1 quadro/s), corte em 5 s de um GIF de 30 s, proporções 4:1, 1:4 e 16:9 com margens brancas, GIF de 16 px, transparência e GIF parado recusado. | Passou |
| C. GIF | 4 GIFs públicos (Wikimedia Commons: Rotating earth, Newton's cradle, Loading icon, Animexample). Saída comparada com a conversão anterior: no máximo 0,5% de pixels diferentes, mesmo número de quadros e mesma duração. | Passou |
| C. GIF | GIF grande: 45 MB, 1280×720, 38 s a 20 quadros/s. Convertido em 0,5 s, com pico de 94 MB de memória; saiu com 30 quadros de 240×240 e aviso de corte. | Passou |
| C. GIF | Problema encontrado e corrigido: áreas transparentes saíam com a cor oculta da paleta (por exemplo, rosa) em vez de branco. Agora são achatadas sobre branco; o resto da conversão ficou igual. | Corrigido |
| D. Vídeo | 13 arquivos: H.264 720p 12 s, VP9 retrato, MPEG-4 ultrawide 2,37:1, 4K MOV, MKV de 0,4 s, MP4 de 2 min, vídeo de 46 MB, Big Buck Bunny e Jellyfish (públicos). Todos com 240×240, proporção certa e no máximo 30 quadros, em 0,6 a 1,6 s e com no máximo 430 MB de memória. | Passou |
| D. Vídeo | Recusas com mensagem clara: 55,7 MB, arquivo corrompido, só áudio (m4a e mp4), imagem renomeada para .mp4, GIF na página de vídeo e vídeo na página de GIF. | Passou |
| D. Vídeo | Problema encontrado e corrigido: uma imagem renomeada para .mp4 travava o FFmpeg (fundo de duração infinita). | Corrigido |
| E. Rotação | 7 testes do agendador (`linux/test-slideshow.c`), com relógio simulado: exatamente os 8 intervalos, até 3 imagens sem regravação, grupos de 3 acima disso, remoção mantendo a imagem atual, 24 trocas em 24 h a 1 hora, relógio que volta no tempo, pausa e persistência. | Passou |
| CI do GitHub | Execução 50698481911: testes Python no Ubuntu e no Windows (3.11 e 3.13), conversão de mídia, compilação da extensão e testes do agendador e da escala. | Passou |
| Instalação | ZIP baixado do GitHub após a publicação: instalador executável, instalação e `configure.py` em pasta pessoal vazia. | Passou |
| Instalação | Passos do README em uma pasta pessoal vazia: instalação, extração do AppImage, `configure.py` e primeira compilação (novo prefixo Wine, 34 s), com checksum válido. | Passou |

### Testes físicos (com a MiniTela conectada)

Registro dos comandos USB por uma versão de diagnóstico da extensão (`-DMINITELA_TRACE`,
só observa).

| Teste | Resultado registrado |
|---|---|
| Envio de vídeo pela interface (Big Buck Bunny 10 s) | Conversão em segundo plano, prévia e envio: 2.572.296 bytes em 31 s. A interface mostrou "Vídeo enviado". |
| Envio de GIF transparente (Newton's cradle, 4:3) | 1.130.504 bytes, 5 quadros. |
| Envio de GIF de 24 quadros (Rotating earth) | 2.228.232 bytes. |
| Rotação com 3 imagens (intervalo de 5 min acelerado 20 vezes, para 15 s) | 1 gravação, depois só comandos de página 5→6→7→5… a cada 15,0 s, nenhum durante a gravação. |
| Rotação com 4 imagens | Gravações a cada 3 trocas (grupos 1-2-3, 4-1-2, 3-4-1…), imagens na ordem certa, nenhum comando de página durante as 6 gravações. |
| Rotação: problemas encontrados e corrigidos | Uma gravação feita pela própria rotação era tomada como mídia de outra origem, e o grupo era regravado a cada troca. Após um envio demorado, a imagem seguinte entrava antes de completar o intervalo. |
| Estabilidade (20 min, intervalo acelerado 60 vezes) | 65 ciclos alternando Vídeos, GIFs, WhatsApp e Imagens, 10 pausas e retomadas, 16 Próxima/Anterior: 302 comandos de página, 1 gravação, nenhum comando durante gravação, app sem travar. Memória de 78,5 para 79,3 MB entre o 10º e o 65º ciclo (crescimento pequeno e desacelerando), arquivos abertos estáveis (33 a 39). |
| Lista da rotação em uso | Remover a 3ª imagem pela interface: a imagem atual voltou à 1ª, o grupo foi regravado (2 imagens). Adicionar de volta pelo seletor sem reiniciar: cópia criada em `slideshow/`. |

**Não verificado por mim:** a aparência na telinha. Não há câmera nem leitura da tela do
aparelho, então os registros confirmam o que foi enviado e quando, não o que apareceu.
A conferência visual dos envios acima precisa ser feita pelo usuário.

### Limites

- Telas abaixo de 1024 × 768: a janela usa a escala mínima de 0,75 e o painel lateral rola.
- Durante uma gravação, a tela de envio do fabricante bloqueia a janela (inclusive Pausar).
- Rotação com mais de 3 imagens grava a flash a cada três trocas; com intervalos de
  5 minutos isso dá até cerca de 96 gravações por dia.

## Validação anterior — 30/10/2026

Data: 30/10/2026. Máquina disponível: Omarchy/Arch, Hyprland/Wayland com
XWayland, MiniTela 1.0.20, USB 0324:0324.

## Executado localmente

- Compilação da extensão C com `-Wall -Wextra -Werror`.
- Fluxo com o arquivo Glade real do fabricante: importação dos três slots,
  nomes de arquivo com espaços, tamanho dos seletores dentro da área do monitor,
  prévias, preparação de imagens e GIF, chamada do emissor isolado e ocultar/reabrir.
- Duas rodadas finais do fluxo GTK com o código portável empacotado, além das
  rodadas de diagnóstico, incluindo repetição após mudar a compilação para
  assíncrona. Geração de ACF e verificação de checksum, sem gravar a flash durante
  testes automatizados.
- Instância original instalada: duas passagens pela aba Imagens com os três seletores e duas pela aba GIFs, botão explícito,
  seletor real aceitando o GIF e prévia animada, com cancelamento antes do envio.
- Comando de autostart reutiliza a instância; o atalho reabre o mesmo PID após
  fechar a janela, sem criar duplicatas.
- Instalação Linux executada em pasta temporária: ambiente virtual, instalação de
  Pillow/pySerial, atalho e autostart. Recursos configurados e app instalado aberto
  com o Python do ambiente virtual. Sem USB.
- Interface Python/Tk, duas rodadas: três imagens, GIF de dois quadros, prévia, cancelamento
  preservando o arquivo selecionado e encerramento. Sem USB.
- Protocolo serial: todos os pontos de fragmentação de um frame, recuperação
  após frame inválido, leituras parciais, descoberta VID/PID sem ambiguidade,
  rejeição de tamanho de página inválido e checksum com corrupção.
- Validação de recursos ausentes sem substituir a configuração anterior.

## Correções encontradas

- Acesso personalizado estava escondido dentro da galeria original de GIFs.
  Acrescentado botão direto na aba GIFs, preservando a galeria.
- Preparação síncrona bloqueava a interface; substituída por subprocesso assíncrono.
- Instruções herdavam texto branco sobre fundo claro; cor definida localmente.
- Fechar a janela encerrava os trabalhadores do aplicativo; agora oculta a janela.
- Parser serial descartava o byte A quando o marcador AH vinha dividido entre
  duas leituras; o byte parcial agora é preservado.
- Erro persistente no envio de uma página poderia causar repetição infinita;
  o cliente portável agora reporta o erro.

## Limites desta validação

- Sem reinício ou desligamento real do computador. Autostart configurado;
  confirmação após o próximo login continua pendente.
- Não há Windows nem outras distribuições executáveis neste ambiente. Scripts,
  transporte COM e compilador nativo foram preparados; execução nesses sistemas
  e testes físicos ainda não realizados.
- Recursos do fabricante e compilador são externos e não estão no pacote público.
- O fluxo portável foi testado localmente na interface e no protocolo simulado;
  transferência física por esse novo cliente ainda não foi validada.
- O dispositivo não tem sensor de imagem acessível para comprovar a aparência do
  painel físico. Logs de transferência não substituem inspeção visual do aparelho.
- CI preparado, ainda não executado no GitHub; o repositório permanece local. (Executado depois: veja a validação de 20/12/2026.)

## Correção de persistência em 30/10/2026

O teste posterior do usuário mostrou retorno à página WhatsApp após fechar a tampa
ou desligar. GSettings conservava apenas as telas habilitadas, sem a página atual;
a conexão USB também precisava de recuperação na retomada.

- Adicionado `display.ini` com página, posição manual e rolagem.
- Teste GTK com interface real e emissor isolado: restaura Imagens/posição 3 em
  janela oculta, salva mudança manual de página e restaura essa mudança em uma
  nova instância.
- Quatro testes do supervisor: suspensão/retomada, mudança do dispositivo USB,
  saída inesperada do app e encerramento deliberado sem reinício.
- Serviço instalado e ativo; inicialização real oculta restaurou Imagens/posição 1.
- Dois reinícios reais do aplicativo via serviço restauraram a página sem abrir
  ou reconfigurar a interface. Suspensão e desligamento físicos não realizados.
- A recuperação altera a página em execução; não regrava a flash nem o firmware.
