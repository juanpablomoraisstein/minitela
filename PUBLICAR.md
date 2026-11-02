# Publicar no GitHub

O projeto pode ser publicado a partir deste repositório Git. Para publicar uma
cópia na sua própria conta, configure sua identidade local e conecte um
repositório remoto, conforme os passos abaixo.

Na pasta do projeto, defina seus dados somente neste repositório:

```sh
git config user.name "SEU NOME"
git config user.email "SEU EMAIL OU EMAIL NOREPLY DO GITHUB"
git add .
git commit -m "MiniTela: imagens, GIFs e instaladores Windows e Linux"
```

Depois de escolher a conta e o nome, crie um repositório vazio no GitHub e use
a URL fornecida por ele:

```sh
git remote add origin URL_DO_REPOSITORIO
git push -u origin main
```

Ao publicar, o workflow configurado executará os testes Windows/Linux. Os testes
não incluem recursos do fabricante nem hardware USB e não substituem a validação
física. Não adicione settings.json, fotos pessoais, GIFs, ACFs, compiladores,
DLLs, firmware ou credenciais ao repositório. O ZIP contém apenas os fontes,
licença, documentação e testes deste projeto.
