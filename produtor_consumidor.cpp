#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <queue>
#include <random>
#include <string>
#include <thread>
#include <vector>

// ============================================================================
// SEMINARIO DE PROGRAMACAO CONCORRENTE (PC17SW)
// Tema: Biblioteca Padrao de Concorrencia do C++ Moderno
// Problema (Toy Exemplo): Produtor-Consumidor com Buffer Limitado
//
// Recursos da Biblioteca Padrao C++ utilizados:
//   - std::thread            : Criacao e gerenciamento das threads produtoras
//   - std::async / future    : Execucao assincrona dos consumidores com retorno
//   - std::mutex             : Exclusao mutua (buffer compartilhado e log)
//   - std::lock_guard        : Bloqueio RAII simples (secoes criticas curtas)
//   - std::unique_lock       : Bloqueio RAII flexivel (exigido pelo wait())
//   - std::condition_variable: Sincronizacao sem espera ocupada (busy-waiting)
//   - std::atomic            : Geracao thread-safe de IDs sequenciais
// ============================================================================

// Configuracoes do experimento (faceis de ajustar para demonstracao no video)
constexpr std::size_t CAPACIDADE_BUFFER = 5;
constexpr int NUM_PRODUTORES = 2;
constexpr int NUM_CONSUMIDORES = 3;
constexpr int ITENS_POR_PRODUTOR = 10;

// Mutex exclusivo para evitar mistura de caracteres na saida do terminal
std::mutex mtx_log;

void registrar_log(const std::string& mensagem) {
    // std::lock_guard usa RAII: trava ao criar e destrava automaticamente ao sair do escopo
    std::lock_guard<std::mutex> lock(mtx_log);
    std::cout << mensagem << '\n';
}

// Unidade de dado produzida e consumida
struct Item {
    int id;
    int produtor_id;
    int valor;
};

// Estatisticas retornadas por cada consumidor via std::future
struct EstatisticasConsumidor {
    int consumidor_id = 0;
    int itens_consumidos = 0;
    long long soma_valores = 0;
};

// ----------------------------------------------------------------------------
// Monitor: BufferLimitado
// Encapsula o recurso compartilhado e toda a logica de sincronizacao.
// ----------------------------------------------------------------------------
class BufferLimitado {
private:
    std::queue<Item> fila_;
    const std::size_t capacidade_;
    bool encerrado_ = false;

    std::mutex mtx_;
    std::condition_variable cv_nao_cheio_;
    std::condition_variable cv_nao_vazio_;

public:
    explicit BufferLimitado(std::size_t capacidade) : capacidade_(capacidade) {}

    // Insere um item no buffer; bloqueia a thread se o buffer estiver cheio
    void produzir(const Item& item) {
        std::unique_lock<std::mutex> lock(mtx_);

        if (fila_.size() >= capacidade_) {
            registrar_log("  [ESPERA]     Produtor " + std::to_string(item.produtor_id) +
                          " bloqueado: buffer CHEIO (" + std::to_string(fila_.size()) +
                          "/" + std::to_string(capacidade_) + ")");
        }

        // O predicado lambda protege contra "spurious wakeups" (despertares espurios)
        cv_nao_cheio_.wait(lock, [this]() {
            return fila_.size() < capacidade_;
        });

        fila_.push(item);
        registrar_log("[PRODUTOR " + std::to_string(item.produtor_id) + "]  Produziu Item #" +
                      std::to_string(item.id) + " (valor=" + std::to_string(item.valor) +
                      ") | Buffer: " + std::to_string(fila_.size()) + "/" +
                      std::to_string(capacidade_));

        // Libera o mutex ANTES de notificar (boa pratica para evitar contencao imediata)
        lock.unlock();
        cv_nao_vazio_.notify_one();
    }

    // Remove um item do buffer; retorna false quando a producao encerrou e a fila esvaziou
    bool consumir(int consumidor_id, Item& item_saida) {
        std::unique_lock<std::mutex> lock(mtx_);

        if (fila_.empty() && !encerrado_) {
            registrar_log("  [ESPERA]     Consumidor " + std::to_string(consumidor_id) +
                          " bloqueado: buffer VAZIO (0/" + std::to_string(capacidade_) + ")");
        }

        // Aguarda ate existir pelo menos um item OU a producao ser encerrada
        cv_nao_vazio_.wait(lock, [this]() {
            return !fila_.empty() || encerrado_;
        });

        // Se foi acordado pelo encerramento e nao ha mais itens pendentes, finaliza
        if (fila_.empty() && encerrado_) {
            return false;
        }

        item_saida = fila_.front();
        fila_.pop();
        registrar_log("[CONSUMIDOR " + std::to_string(consumidor_id) + "] Consumiu Item #" +
                      std::to_string(item_saida.id) + " (valor=" + std::to_string(item_saida.valor) +
                      ", de P" + std::to_string(item_saida.produtor_id) + ") | Buffer: " +
                      std::to_string(fila_.size()) + "/" + std::to_string(capacidade_));

        lock.unlock();
        cv_nao_cheio_.notify_one();
        return true;
    }

    // Sinaliza a todos os consumidores que nenhum novo item sera produzido
    void encerrar() {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            encerrado_ = true;
        }
        // Acorda TODAS as threads consumidoras que possam estar dormindo no wait()
        cv_nao_vazio_.notify_all();
    }
};

// ----------------------------------------------------------------------------
// Funcao executada pelas threads produtoras (via std::thread)
// ----------------------------------------------------------------------------
void tarefa_produtor(int produtor_id,
                     int quantidade_itens,
                     BufferLimitado& buffer,
                     std::atomic<int>& gerador_id,
                     long long& soma_produzida_out) {
    // Gerador aleatorio local por thread (evita data race do rand() global)
    std::mt19937 rng(static_cast<unsigned>(1000 + produtor_id * 37));
    std::uniform_int_distribution<int> dist_valor(10, 99);
    std::uniform_int_distribution<int> dist_tempo_ms(30, 80);

    long long soma_local = 0;

    for (int i = 0; i < quantidade_itens; ++i) {
        // Simula o tempo de geracao/preparo do dado fora da regiao critica
        std::this_thread::sleep_for(std::chrono::milliseconds(dist_tempo_ms(rng)));

        Item item{
            gerador_id.fetch_add(1),
            produtor_id,
            dist_valor(rng)
        };
        soma_local += item.valor;

        buffer.produzir(item);
    }

    soma_produzida_out = soma_local;
    registrar_log(">>> Produtor " + std::to_string(produtor_id) + " finalizou sua producao.");
}

// ----------------------------------------------------------------------------
// Funcao executada pelas tarefas consumidoras (via std::async / std::future)
// ----------------------------------------------------------------------------
EstatisticasConsumidor tarefa_consumidor(int consumidor_id, BufferLimitado& buffer) {
    std::mt19937 rng(static_cast<unsigned>(2000 + consumidor_id * 53));
    std::uniform_int_distribution<int> dist_tempo_ms(140, 260);

    EstatisticasConsumidor stats;
    stats.consumidor_id = consumidor_id;

    Item item{};
    while (buffer.consumir(consumidor_id, item)) {
        // Simula processamento do item fora da regiao critica
        std::this_thread::sleep_for(std::chrono::milliseconds(dist_tempo_ms(rng)));
        stats.itens_consumidos++;
        stats.soma_valores += item.valor;
    }

    registrar_log("<<< Consumidor " + std::to_string(consumidor_id) +
                  " encerrado (consumiu " + std::to_string(stats.itens_consumidos) + " itens).");
    return stats;
}

int main() {
    std::cout << "============================================================\n";
    std::cout << "  PRODUTOR-CONSUMIDOR COM BUFFER LIMITADO (C++ MODERNO)\n";
    std::cout << "============================================================\n";
    std::cout << "Capacidade do buffer : " << CAPACIDADE_BUFFER << "\n";
    std::cout << "Produtores (thread)  : " << NUM_PRODUTORES << " (" << ITENS_POR_PRODUTOR
              << " itens cada)\n";
    std::cout << "Consumidores (async) : " << NUM_CONSUMIDORES << "\n";
    std::cout << "Nucleos disponiveis  : " << std::thread::hardware_concurrency() << "\n";
    std::cout << "============================================================\n\n";

    const auto inicio = std::chrono::steady_clock::now();

    BufferLimitado buffer(CAPACIDADE_BUFFER);
    std::atomic<int> gerador_id{1};

    // 1. Lanca os consumidores com std::async (retornando resultados via std::future)
    std::vector<std::future<EstatisticasConsumidor>> futuros_consumidores;
    futuros_consumidores.reserve(NUM_CONSUMIDORES);

    for (int id = 1; id <= NUM_CONSUMIDORES; ++id) {
        futuros_consumidores.push_back(
            std::async(std::launch::async, tarefa_consumidor, id, std::ref(buffer))
        );
    }

    // 2. Lanca os produtores com std::thread
    std::vector<std::thread> threads_produtoras;
    std::vector<long long> somas_produtores(NUM_PRODUTORES, 0);
    threads_produtoras.reserve(NUM_PRODUTORES);

    for (int i = 0; i < NUM_PRODUTORES; ++i) {
        threads_produtoras.emplace_back(
            tarefa_produtor,
            i + 1,
            ITENS_POR_PRODUTOR,
            std::ref(buffer),
            std::ref(gerador_id),
            std::ref(somas_produtores[i])
        );
    }

    // 3. Aguarda todos os produtores terminarem (sincronizacao com join)
    for (auto& t : threads_produtoras) {
        t.join();
    }

    // 4. Notifica que a producao terminou para os consumidores drenarem a fila e encerrarem
    buffer.encerrar();

    // 5. Coleta os resultados de cada consumidor via std::future::get()
    int total_consumido = 0;
    long long soma_total_consumida = 0;
    std::vector<EstatisticasConsumidor> resumo_consumidores;

    for (auto& futuro : futuros_consumidores) {
        EstatisticasConsumidor stats = futuro.get();
        total_consumido += stats.itens_consumidos;
        soma_total_consumida += stats.soma_valores;
        resumo_consumidores.push_back(stats);
    }

    const auto fim = std::chrono::steady_clock::now();
    const auto duracao_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(fim - inicio).count();

    // Calculo do total produzido para validacao de consistencia (ausencia de data races)
    const int total_produzido = NUM_PRODUTORES * ITENS_POR_PRODUTOR;
    long long soma_total_produzida = 0;
    for (long long s : somas_produtores) {
        soma_total_produzida += s;
    }

    std::cout << "\n============================================================\n";
    std::cout << "  RESUMO E VALIDACAO DE CONSISTENCIA\n";
    std::cout << "============================================================\n";
    for (const auto& s : resumo_consumidores) {
        std::cout << "  Consumidor " << s.consumidor_id << ": "
                  << std::setw(2) << s.itens_consumidos << " itens | soma = "
                  << s.soma_valores << "\n";
    }
    std::cout << "------------------------------------------------------------\n";
    std::cout << "  Total produzido : " << total_produzido
              << " itens | soma = " << soma_total_produzida << "\n";
    std::cout << "  Total consumido : " << total_consumido
              << " itens | soma = " << soma_total_consumida << "\n";
    std::cout << "  Integridade     : "
              << ((total_produzido == total_consumido && soma_total_produzida == soma_total_consumida)
                      ? "OK (nenhum item perdido ou corrompido)"
                      : "ERRO DE SINCRONIZACAO!")
              << "\n";
    std::cout << "  Tempo total     : " << duracao_ms << " ms\n";
    std::cout << "============================================================\n";

    return 0;
}
