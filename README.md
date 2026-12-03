# Programação Concorrente em C++ Moderno — Produtor-Consumidor com Buffer Limitado

Projeto desenvolvido para o seminário da disciplina **Programação Concorrente (PC17SW)** — UTFPR Campus Dois Vizinhos.

## Recursos da Biblioteca Padrão C++ Demonstrados

| Recurso | Cabeçalho | Papel no código |
| :--- | :--- | :--- |
| `std::thread` | `<thread>` | Criação e gerenciamento das threads produtoras (`emplace_back`, `join`, `hardware_concurrency`) |
| `std::async` e `std::future` | `<future>` | Execução assíncrona dos consumidores com retorno tipado das estatísticas (`std::launch::async`, `future::get()`) |
| `std::mutex` | `<mutex>` | Garantia de exclusão mútua no acesso ao buffer compartilhado e na escrita do log |
| `std::lock_guard` | `<mutex>` | Gerenciamento RAII do mutex em seções críticas simples (`registrar_log` e `encerrar`) |
| `std::unique_lock` | `<mutex>` | Gerenciamento RAII flexível exigido por `std::condition_variable::wait()` e desbloqueio explícito antes do `notify` |
| `std::condition_variable` | `<condition_variable>` | Sincronização entre produtores e consumidores sem espera ocupada (`wait` com predicado, `notify_one`, `notify_all`) |
| `std::atomic` | `<atomic>` | Geração *thread-safe* de IDs sequenciais para os itens produzidos |

## Pré-requisitos (Windows)

Instalar o compilador MinGW-w64 (WinLibs) via `winget`:

```powershell
winget install --id BrechtSanders.WinLibs.POSIX.UCRT --exact
```

Após instalar, feche e reabra o terminal (ou o VS Code) para atualizar o `PATH`.

## Como Compilar e Executar

Na pasta do projeto (`Programa-o-Concorrente-C-`):

```powershell
g++ -std=c++20 -Wall -Wextra -O2 produtor_consumidor.cpp -o produtor_consumidor.exe
.\produtor_consumidor.exe
```

## O que observar na execução

1. **Bloqueio sem espera ocupada:** Quando os produtores são mais rápidos que os consumidores e o buffer atinge `5/5`, aparecem mensagens `[ESPERA] ... buffer CHEIO` enquanto as threads aguardam no `cv_nao_cheio_.wait(...)`.
2. **Encerramento limpo (sem deadlock):** Após todos os produtores finalizarem (`join()`), o `main` chama `buffer.encerrar()`, que acorda todos os consumidores com `notify_all()` para drenarem o restante da fila e encerrarem.
3. **Validação de integridade:** Ao final, o programa compara a quantidade e a soma dos valores produzidos contra os valores coletados via `std::future::get()`, comprovando ausência de *data races* ou perda de itens.
