# Testes com Android real

Estes testes ficam fora do CTest porque exigem aparelho físico, rede local,
Depuração sem fio e autorização ADB. Nenhum resultado é simulado.

1. No Android, abra **Opções do desenvolvedor > Depuração sem fio**.
2. Se necessário, execute no JLScript:

   ```jls
   import #connector
   show(#connector.adbPair("IP", PORTA_DE_PAIRING, "123456"))
   ```

3. Atualize em `connector_android_real.jls` o IP e a porta de conexão (que pode
   ser diferente da porta de pairing).
4. Execute `jls run tests/manual/connector_android_real.jls`.

O roteiro valida conexão, estado, erro, marca, modelo, bateria,
armazenamento, memória, estatísticas e desconexão contra o dispositivo real.
