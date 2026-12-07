# Goat Launcher

Launcher para Windows 10 e 11. A versão mais recente fica na seção [Releases](https://github.com/DHblocks/Launcher-GOAT/releases/latest).

A versão em desenvolvimento 2.1.0 adiciona o catálogo Modrinth na área Mods, com abas para mods, texturas, modpacks e shaders. Mods, texturas e shaders podem ser instalados em um modpack quando existe uma versão compatível.

O catálogo pesquisa o Modrinth por páginas e filtra as versões pelo Minecraft e pelo loader do modpack. A importação de modpacks `.mrpack` e a instalação automática de dependências obrigatórias ainda não estão disponíveis; o launcher informa essa limitação antes de concluir ações relacionadas.

## Instalação

Baixe `Launcher Goat Setup.exe` da Release mais recente e execute o instalador. Ele instala somente para a conta atual do Windows. Há também um instalador legado para quem precisa conservar a versão anterior.

O launcher verifica novas versões no GitHub ao abrir. Se houver atualização, mostra uma confirmação, valida o SHA-256 do pacote e reinicia após aplicar os arquivos.

## Compilar

Requisitos: CMake, Ninja, Qt 6.12.1 para MinGW 15.1.0 e Inno Setup 7.

```powershell
cmake --preset qt-mingw-release
cmake --build --preset qt-mingw-release
```

Para gerar o instalador, compile `Instalador/GoatLauncher.iss` com Inno Setup. Para criar o ZIP e o manifesto de atualização, rode `python update-server/publish_release.py`. As instruções de Release estão em [update-server/README.md](update-server/README.md).

## Licenças

O código do launcher é distribuído sob GNU GPL v3. Os avisos e materiais de licença das dependências incluídas estão em `LICENSING/`.

