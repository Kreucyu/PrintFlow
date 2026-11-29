# Prometheus + Grafana (OPCIONAL)

> **Não é necessário para a apresentação.** O painel do terminal (`monitor`) já mostra tudo. Esta pasta
> existe para quem quiser ver as métricas num Grafana de verdade. Estes arquivos **não foram testados**
> neste ambiente; use como ponto de partida.

## Como funciona (sem servidor HTTP no PrintFlow)

```
PrintFlow --prometheus <pasta>/printflow.prom      (regrava o arquivo a cada 2 s reais)
        │
        ▼
node_exporter (Linux) ou windows_exporter (Windows) com o "textfile collector" lendo <pasta>
        │  expõe http://localhost:9100/metrics  (ou :9182 no windows_exporter)
        ▼
Prometheus (prometheus.yml desta pasta) ──> Grafana (grafana-printflow.json desta pasta)
```

## Passo a passo

1. Rode o PrintFlow exportando para uma pasta:
   * Windows: `build\printflow.exe --prometheus C:\metricas\printflow.prom`
   * Linux: `./build/printflow --prometheus /var/lib/node_exporter/textfile/printflow.prom`
2. Rode o exporter apontando para essa pasta:
   * Linux: `node_exporter --collector.textfile.directory=/var/lib/node_exporter/textfile`
   * Windows: `windows_exporter.exe --collectors.enabled "textfile" --collector.textfile.directories C:\metricas`
     (o nome exato das opções muda entre versões; confira `--help`)
3. Rode o Prometheus com o `prometheus.yml` desta pasta (ajuste a porta: 9100 node_exporter, 9182 windows_exporter).
4. No Grafana: adicione o Prometheus como *data source* e importe `grafana-printflow.json`
   (Dashboards → Import), escolhendo esse data source.

Para conferir sem nada disso, use o comando `prometheus` no PrintFlow: ele mostra o mesmo texto que vai para o arquivo.
