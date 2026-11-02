# Registro de validação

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
- CI preparado, ainda não executado no GitHub; o repositório permanece local.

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
