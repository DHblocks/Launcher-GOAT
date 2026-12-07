# Publicar uma atualização do Goat Launcher

O launcher procura um arquivo `update.json` na página de downloads da Release mais recente do repositório público `DHblocks/Launcher-GOAT`. Quando encontra uma versão superior, pede confirmação, baixa o ZIP, confere o SHA-256 e substitui os arquivos do programa depois que o launcher fecha.

## Gerar os arquivos da Release

1. Atualize a versão em `CMakeLists.txt` e `Instalador/GoatLauncher.iss`.
2. Compile o launcher:

   ```powershell
   cmake --preset qt-mingw-release
   cmake --build --preset qt-mingw-release
   ```

3. Gere o pacote de atualização e o manifesto:

   ```powershell
   python update-server/publish_release.py
   ```

4. Crie uma Release no GitHub com a mesma versão como tag, por exemplo `v2.1.0`, e envie estes arquivos como assets:
   - `update-server/releases/GoatLauncher-<versão>.zip`
   - `update-server/releases/update.json`
   - `Instalador/Launcher Goat Setup.exe`
   - `Instalador/Launcher Goat Setup Legado 2.0.1.exe` (opcional, somente para guardar o instalador anterior)

O arquivo `update-config.json` aponta para `/releases/latest/download/`; por isso, a Release publicada precisa ser pública, estável e conter o ZIP e `update.json` com esses nomes. Não coloque `update-config.json` dentro do ZIP de atualização: o instalador grava a URL e preserva a configuração existente.

## Conteúdo do pacote

O ZIP inclui o executável, DLLs e plugins Qt da compilação Release. Não inclui `update-config.json`, arquivos temporários do CMake, banco de dados local ou dados de instâncias. O arquivo de manifesto registra versão, nome do ZIP e hash SHA-256.

## Instalação e avisos

O instalador usa a pasta `%LOCALAPPDATA%\Programs\Goat Launcher` e não requer privilégios de administrador. Não é assinado Authenticode, então o Windows pode exibir um aviso de editor desconhecido. Distribua os avisos de licença incluídos junto do aplicativo.

