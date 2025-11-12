// Bibliotecas essenciais para o funcionamento do projeto.
#include <WiFi.h>             // Para gerenciar a conexão WiFi.
#include <WiFiManager.h>      // Facilita a configuração do WiFi por um portal web.
#include <HTTPClient.h>       // Para fazer requisições HTTP e enviar dados para a API.
#include <ArduinoJson.h>      // Para montar e ler dados no formato JSON.
#include <Wire.h>             // Para comunicação com o display OLED via I2C.
#include <Adafruit_SSD1306.h> // Biblioteca específica para o display OLED SSD1306.
#include <DHT.h>              // Para ler os dados do sensor de temperatura e umidade DHT22.
#include <time.h>             // Para sincronizar e gerenciar o relógio interno.

// === DEFINIÇÕES GERAIS DO HARDWARE ===
// Pinos onde os sensores e botões estão conectados no ESP32.
#define DHT_PIN 2               // Pino do sensor de temperatura e umidade.
#define DHT_TYPE DHT22          // Modelo do sensor DHT utilizado.
#define MQ_PIN 36               // Pino do sensor de qualidade do ar (analógico).
#define BOTAO_PIN 0             // Pino do botão de reset do WiFi (usar GPIO0 com cuidado).
#define PLUVIOMETRO_PIN 4       // Pino do sensor de chuva (pluviômetro).
#define HIGROMETRO_PIN 35       // Pino do sensor de umidade do solo (higrômetro).
#define SENSOR_CHUVA_PIN 5      // Pino do sensor digital de chuva.

// Configurações do display OLED.
#define SCREEN_WIDTH 128        // Largura do display em pixels.
#define SCREEN_HEIGHT 64        // Altura do display em pixels.
#define OLED_RESET -1           // Pino de reset do display (-1 indica que não estamos usando um pino dedicado).

// Endereços da API para onde os dados serão enviados.
const char* sensorApiURL = "https://pratico.app.br/api/sensores";
const char* statusApiURL = "https://pratico.app.br/api/status_modulo.php";

// Configurações para sincronização do horário via internet (NTP).
const char* ntpServer = "pool.ntp.org";    // Servidor NTP público e confiável.
const long gmtOffset_sec = -3 * 3600;      // Fuso horário do Brasil (GMT-3).
const int daylightOffset_sec = 0;          // Horário de verão desativado.

// === INICIALIZAÇÃO DOS OBJETOS ===
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
WiFiManager wm; // Objeto para gerenciar o portal de configuração do WiFi.

// === VARIÁVEIS GLOBAIS ===
// Armazenam as leituras dos sensores e o estado do sistema.
float temperatura, umidade;
int qualidadeAr, pluviometro, higrometro;
bool sensorChuva;
bool wifiConectado = false; // Flag para sabermos se o WiFi está ativo.
unsigned long ultimoEnvioSensor = 0; // Controla o tempo desde o último envio de dados dos sensores.
unsigned long ultimoEnvioStatus = 0; // Controla o tempo desde o último envio de status dos módulos.

// Intervalos de tempo para as tarefas, em milissegundos.
const unsigned long intervaloEnvioSensor = 30000; // Envia dados dos sensores a cada 30 segundos.
const unsigned long intervaloEnvioStatus = 60000; // Envia o status dos módulos a cada 60 segundos.

// Nomes do dispositivo para identificação na rede e na API.
String nomeDispositivo = "EstacaoSolar01";
String nomeDispositivoPersonalizado = ""; // Pode ser alterado pelo usuário no portal WiFi.

// O nome do Access Point será único para cada dispositivo, baseado no seu endereço MAC.
String nomeAP_fixo = "";

// Estrutura para guardar o status de cada módulo (se está conectado e funcionando).
struct ModuloStatus {
  bool visor = false;
  bool sensorCO2 = false;
  bool sensorTempUmid = false;
  bool pluviometro = false;
  bool higrometro = false;
  bool sensorChuva = false;
} moduloStatus;

// Variáveis para controlar a exibição das telas no display.
unsigned long ultimaTrocaTela = 0;
const unsigned long intervaloTrocaTela = 4000; // Cada tela fica visível por 4 segundos.
int telaAtual = 0;
const int totalTelas = 10; // Número total de telas para o carrossel de informações.

// Variáveis para armazenar data e hora.
bool horarioSincronizado = false; // Flag que indica se o relógio foi sincronizado com a internet.
String horaAtual = "--:--";
String dataAtual = "--/--/----";

// === PROTÓTIPOS DAS FUNÇÕES (DECLARAÇÕES) ===
// Ajuda o compilador a saber que essas funções existem antes de serem usadas.
void verificarDisplay();
void verificarModulos();
void configurarWiFiManager();
void configurarNTP();
void atualizarHorario();
void verificarBotaoWiFi();
void lerSensores();
void enviarDadosSensores();
void enviarStatusCompleto();
void atualizarDisplay();
void mostrarTelaLogo();
void mostrarTelaTemperatura();
void mostrarTelaUmidade();
void mostrarTelaCO2();
void mostrarTelaPluviometro();
void mostrarTelaHigrometro();
void mostrarTelaSensorChuva();
void mostrarTelaWiFi();
void mostrarTelaHorario();
void mostrarTelaStatusGeral();
void mostrarStatusSerial();
void mostrarStatus(String mensagem, int duracao);
String obterNomeExibicao();
String obterNomeAP();


// --- FUNÇÃO SETUP: Executa uma única vez quando o dispositivo liga ---
void setup() {
  Serial.begin(115200); // Inicia a comunicação serial para debug.
  Serial.println("=== ESTACAO METEOROLOGICA INICIANDO ===");

  // Cria um nome único para o Access Point usando parte do endereço MAC do ESP32.
  // Isso garante que cada estação terá um nome de rede diferente.
  nomeAP_fixo = "EstacaoSolar_" + WiFi.macAddress().substring(9, 17);
  nomeAP_fixo.replace(":", "");

  // Configura os pinos dos sensores e do botão como entrada.
  pinMode(BOTAO_PIN, INPUT_PULLUP); // PULLUP ativa o resistor interno, o botão só precisa ser ligado ao GND.
  pinMode(PLUVIOMETRO_PIN, INPUT);
  pinMode(HIGROMETRO_PIN, INPUT);
  pinMode(SENSOR_CHUVA_PIN, INPUT_PULLUP);

  // Inicia os componentes.
  dht.begin();
  verificarDisplay(); // Checa se o display está conectado e funcionando.

  mostrarStatus("Iniciando...", 2000);

  verificarModulos(); // Faz uma varredura inicial em todos os sensores.
  configurarWiFiManager(); // Tenta conectar a uma rede salva ou inicia o portal de configuração.

  // Se a conexão WiFi foi bem-sucedida, sincroniza o relógio.
  if (wifiConectado) {
    configurarNTP();
    enviarStatusCompleto(); // Envia o primeiro status dos módulos para a API.
  }

  mostrarStatus("Sistema pronto!", 2000);
}

// --- FUNÇÃO LOOP: Executa continuamente após o setup ---
void loop() {
  unsigned long agora = millis(); // Pega o tempo atual para controle das tarefas.

  verificarBotaoWiFi(); // Verifica se o botão de reset do WiFi foi pressionado.
  lerSensores();      // Lê os dados de todos os sensores.

  // Controla a rotação das telas no display OLED.
  if (agora - ultimaTrocaTela >= intervaloTrocaTela) {
    atualizarDisplay();
    ultimaTrocaTela = agora;
  }

  // Lógica para monitorar e reconectar o WiFi.
  if (WiFi.status() == WL_CONNECTED && !wifiConectado) {
    wifiConectado = true;
    Serial.println("WiFi reconectado!");
    if (!horarioSincronizado) { // Se reconectou, tenta sincronizar o relógio de novo.
      configurarNTP();
    }
  } else if (WiFi.status() != WL_CONNECTED && wifiConectado) {
    wifiConectado = false;
    horarioSincronizado = false;
    Serial.println("WiFi desconectado!");
  }

  // Se ficar sem WiFi por 5 minutos, força a reconfiguração.
  static unsigned long ultimaTentativaReconexao = 0;
  if (!wifiConectado && (agora - ultimaTentativaReconexao >= 300000)) {
    Serial.println("5 minutos sem WiFi - tentando reconfigurar...");
    mostrarStatus("Reconfig WiFi...", 2000);
    configurarWiFiManager();
    ultimaTentativaReconexao = agora;
  }

  // Se o relógio estiver sincronizado, atualiza a hora.
  if (horarioSincronizado) {
    atualizarHorario();
  }

  // Se houver conexão com a internet, executa as tarefas de comunicação.
  if (wifiConectado) {
    // Verifica o status dos módulos a cada 30 segundos.
    static unsigned long ultimaVerificacao = 0;
    if (agora - ultimaVerificacao >= 30000) {
      verificarModulos();
      ultimaVerificacao = agora;
    }

    // Envia os dados dos sensores para a API no intervalo definido.
    if (agora - ultimoEnvioSensor >= intervaloEnvioSensor) {
      enviarDadosSensores();
      ultimoEnvioSensor = agora;
    }

    // Envia o status dos módulos para a API no intervalo definido.
    if (agora - ultimoEnvioStatus >= intervaloEnvioStatus) {
      enviarStatusCompleto();
      ultimoEnvioStatus = agora;
    }
  }

  delay(1000); // Pequena pausa para estabilidade do sistema.
}

// Retorna o nome do dispositivo a ser exibido (o personalizado, se houver).
String obterNomeExibicao() {
  if (nomeDispositivoPersonalizado.length() > 0) {
    return nomeDispositivoPersonalizado;
  }
  return nomeDispositivo;
}

// Retorna o nome único do Access Point.
String obterNomeAP() {
  return nomeAP_fixo;
}

// --- FUNÇÕES DE REDE E TEMPO ---

// Configura e sincroniza o relógio com um servidor NTP.
void configurarNTP() {
  Serial.println("Configurando NTP...");
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  // Tenta sincronizar por até 10 segundos.
  int tentativas = 0;
  while (!time(nullptr) && tentativas < 10) {
    delay(1000);
    tentativas++;
    Serial.print(".");
  }

  if (time(nullptr)) {
    horarioSincronizado = true;
    Serial.println("\nNTP sincronizado!");
    atualizarHorario();
  } else {
    Serial.println("\nFalha na sincronização NTP");
    horarioSincronizado = false;
  }
}

// Atualiza as variáveis de data e hora com base no tempo sincronizado.
void atualizarHorario() {
  if (!horarioSincronizado) return;
  time_t now;
  struct tm timeinfo;
  time(&now);
  localtime_r(&now, &timeinfo);

  char horaBuffer[10];
  char dataBuffer[15];

  strftime(horaBuffer, sizeof(horaBuffer), "%H:%M:%S", &timeinfo);
  strftime(dataBuffer, sizeof(dataBuffer), "%d/%m/%Y", &timeinfo);

  horaAtual = String(horaBuffer);
  dataAtual = String(dataBuffer);
}

// --- FUNÇÕES DE VERIFICAÇÃO DE MÓDULOS ---

// Testa a comunicação com o display OLED.
void verificarDisplay() {
  Serial.println("Verificando display OLED...");

  Wire.begin();
  Wire.beginTransmission(0x3C); // Endereço I2C padrão do display SSD1306.
  byte error = Wire.endTransmission();

  if (error != 0) {
    Serial.println("ERRO: Display OLED não encontrado no I2C!");
    moduloStatus.visor = false;
    return;
  }

  // Se encontrou o dispositivo, tenta inicializar a biblioteca.
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("ERRO: Falha na inicialização do display!");
    moduloStatus.visor = false;
    return;
  }

  // Se tudo deu certo, faz um teste rápido.
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("TESTE");
  display.display();
  delay(100);

  moduloStatus.visor = true;
  Serial.println("Display OLED funcionando corretamente");
}

// Realiza uma checagem completa de todos os sensores para ver se estão respondendo.
void verificarModulos() {
  Serial.println("=== VERIFICANDO MÓDULOS ===");

  // Checagem do Display OLED.
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() == 0) {
    moduloStatus.visor = true;
    Serial.println("Display: OK");
  } else {
    moduloStatus.visor = false;
    Serial.println("Display: DESCONECTADO");
  }

  // Checagem do sensor DHT22.
  Serial.println("Verificando DHT22...");
  float testTemp = dht.readTemperature();
  float testHum = dht.readHumidity();
  delay(100);
  // Verifica se as leituras são números válidos e dentro de uma faixa esperada.
  if (!isnan(testTemp) && !isnan(testHum) && testTemp > -50 && testTemp < 100 && testHum >= 0 && testHum <= 100) {
    moduloStatus.sensorTempUmid = true;
    Serial.println("Sensor Temp/Umidade: OK");
  } else {
    moduloStatus.sensorTempUmid = false;
    Serial.println("Sensor Temp/Umidade: FALHA");
  }

  // Checagem do sensor MQ135 (Qualidade do Ar).
  Serial.println("Verificando MQ135...");
  int gasReadings[3];
  bool mq135Valid = true;
  for (int i = 0; i < 3; i++) {
    gasReadings[i] = analogRead(MQ_PIN);
    delay(50);
  }
  // Se a leitura for 0 ou o máximo do ADC (4095), provavelmente está desconectado.
  for (int i = 0; i < 3; i++) {
    if (gasReadings[i] <= 0 || gasReadings[i] >= 4095) {
      mq135Valid = false;
      break;
    }
  }
  if (mq135Valid) {
    moduloStatus.sensorCO2 = true;
    Serial.println("Sensor CO2: OK");
  } else {
    moduloStatus.sensorCO2 = false;
    Serial.println("Sensor CO2: FALHA");
  }

  // Checagem do Pluviômetro e Higrômetro (sensores analógicos).
  int pluvioReading = analogRead(PLUVIOMETRO_PIN);
  if (pluvioReading > 0 && pluvioReading < 4095) {
    moduloStatus.pluviometro = true;
    Serial.println("Pluviômetro: OK");
  } else {
    moduloStatus.pluviometro = false;
    Serial.println("Pluviômetro: DESCONECTADO");
  }

  int higroReading = analogRead(HIGROMETRO_PIN);
  if (higroReading > 0 && higroReading < 4095) {
    moduloStatus.higrometro = true;
    Serial.println("Higrômetro: OK");
  } else {
    moduloStatus.higrometro = false;
    Serial.println("Higrômetro: DESCONECTADO");
  }

  // Resumo da verificação no Serial Monitor.
  Serial.println("=== RESUMO VERIFICAÇÃO ===");
  Serial.printf("Display: %s\n", moduloStatus.visor ? "OK" : "FALHA");
  Serial.printf("Sensor Temp/Umid: %s\n", moduloStatus.sensorTempUmid ? "OK" : "FALHA");
  Serial.printf("Sensor CO2: %s\n", moduloStatus.sensorCO2 ? "OK" : "FALHA");
  Serial.printf("Pluviômetro: %s\n", moduloStatus.pluviometro ? "OK" : "FALHA");
  Serial.printf("Higrômetro: %s\n", moduloStatus.higrometro ? "OK" : "FALHA");
  Serial.println("=== FIM VERIFICAÇÃO ===");
}

// Configura a biblioteca WiFiManager para facilitar a conexão.
void configurarWiFiManager() {
  // Adiciona um campo extra no portal para o usuário definir um nome para o dispositivo.
  WiFiManagerParameter custom_device_name("device_name", "Nome do Dispositivo", nomeDispositivo.c_str(), 32);
  wm.addParameter(&custom_device_name);

  // Tenta conectar à última rede WiFi usada.
  if (wm.autoConnect(obterNomeAP().c_str(), "12345678")) {
    Serial.println("✓ Conectado automaticamente à rede salva!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    mostrarStatus("WiFi conectado!", 2000);
    wifiConectado = true;
  } 
  // Se não conseguir conectar, abre um portal de configuração.
  else {
    Serial.println("✗ Falha ao conectar. Iniciando portal de configuração.");
    mostrarStatus("Modo Config ON", 2000);
    mostrarStatus("AP: " + obterNomeAP(), 3000);

    // O dispositivo cria seu próprio ponto de acesso (AP).
    // Conecte-se a ele pelo celular ou PC para configurar o WiFi.
    if (!wm.startConfigPortal(obterNomeAP().c_str(), "12345678")) {
      Serial.println("✗ Timeout do portal de configuração. Tentará novamente.");
      mostrarStatus("Config timeout", 2000);
      wifiConectado = false;
    } else {
      Serial.println("✓ Portal de configuração finalizado.");
      // Salva o nome personalizado, se o usuário digitou algum.
      nomeDispositivoPersonalizado = custom_device_name.getValue();
      wifiConectado = (WiFi.status() == WL_CONNECTED);
      if(wifiConectado){
          mostrarStatus("WiFi conectado!", 2000);
      } else {
          mostrarStatus("Config OK, sem conn", 3000);
      }
    }
  }
}

// --- FUNÇÕES DE INTERAÇÃO E SENSORES ---

// Verifica se o botão foi pressionado por 10 segundos para limpar as configurações de WiFi.
void verificarBotaoWiFi() {
  static unsigned long tempoInicioPressionamento = 0;
  static bool botaoFoiPressionado = false;
  bool botaoPressionado = (digitalRead(BOTAO_PIN) == LOW); // LOW porque usamos INPUT_PULLUP.

  if (botaoPressionado && !botaoFoiPressionado) {
    tempoInicioPressionamento = millis();
    botaoFoiPressionado = true;
    Serial.println("Botão pressionado - mantenha por 10s para reset WiFi");
  }

  // Se o botão for mantido pressionado por 10 segundos...
  if (botaoPressionado && botaoFoiPressionado && (millis() - tempoInicioPressionamento >= 10000)) {
    Serial.println("=== RESET WIFI ATIVADO ===");
    mostrarStatus("Reset WiFi...", 2000);
    wm.resetSettings(); // Limpa as credenciais salvas.
    nomeDispositivoPersonalizado = ""; // Limpa o nome personalizado.
    mostrarStatus("Reiniciando...", 2000);
    ESP.restart(); // Reinicia o dispositivo.
  }

  if (!botaoPressionado && botaoFoiPressionado) {
    botaoFoiPressionado = false;
  }
}

// Faz a leitura de todos os sensores e armazena os valores nas variáveis globais.
void lerSensores() {
  temperatura = dht.readTemperature();
  umidade = dht.readHumidity();
  qualidadeAr = analogRead(MQ_PIN);
  pluviometro = analogRead(PLUVIOMETRO_PIN);
  higrometro = analogRead(HIGROMETRO_PIN);
  
  if (moduloStatus.sensorChuva) {
    sensorChuva = !digitalRead(SENSOR_CHUVA_PIN); // Leitura é invertida por causa do PULLUP.
  } else {
    sensorChuva = false;
  }

  // Validação das leituras para garantir que não são errôneas (ex: NaN - Not a Number).
  if (isnan(temperatura) || isnan(umidade)) {
    temperatura = 0;
    umidade = 0;
    moduloStatus.sensorTempUmid = false;
  } else {
    moduloStatus.sensorTempUmid = true;
  }
  
  if (qualidadeAr > 0 && qualidadeAr < 4095) {
      moduloStatus.sensorCO2 = true;
  } else {
      moduloStatus.sensorCO2 = false;
      qualidadeAr = 0;
  }
  
  // Imprime as leituras no Serial Monitor para debug.
  Serial.printf("Temp: %.1f°C, Umid: %.1f%%, CO2: %d, Chuva: %s\n",
                temperatura, umidade, qualidadeAr, sensorChuva ? "SIM" : "NÃO");
}


// --- FUNÇÕES DE COMUNICAÇÃO COM A API ---

// Monta um pacote JSON com os dados dos sensores e o envia para a API.
void enviarDadosSensores() {
  if (!wifiConectado) {
    Serial.println("WiFi não conectado - não enviando dados dos sensores");
    return;
  }

  HTTPClient http;
  http.begin(sensorApiURL);
  http.addHeader("Content-Type", "application/json");

  DynamicJsonDocument doc(1024);
  doc["dispositivo"] = obterNomeExibicao();

  // Envia os dados de cada sensor apenas se o módulo estiver funcionando.
  // Caso contrário, envia um valor padrão (0 ou false).
  if (moduloStatus.sensorTempUmid) {
    doc["temperatura"] = temperatura;
    doc["umidade"] = umidade;
  } else {
    doc["temperatura"] = 0.0;
    doc["umidade"] = 0.0;
  }
  if (moduloStatus.sensorCO2) doc["co2"] = qualidadeAr; else doc["co2"] = 0;
  if (moduloStatus.pluviometro) doc["pluviometro"] = pluviometro; else doc["pluviometro"] = 0;
  if (moduloStatus.higrometro) doc["umidade_solo"] = higrometro; else doc["umidade_solo"] = 0;
  if (moduloStatus.sensorChuva) doc["chuva"] = sensorChuva; else doc["chuva"] = false;

  String jsonString;
  serializeJson(doc, jsonString);

  Serial.println("Enviando dados dos sensores:");
  Serial.println(jsonString);

  int httpResponseCode = http.POST(jsonString);

  // Verifica a resposta do servidor.
  if (httpResponseCode == 201) { // 201 Created é a resposta esperada para um POST bem-sucedido.
    Serial.println("✓ Dados dos sensores enviados com sucesso!");
  } else {
    Serial.printf("✗ Erro ao enviar dados dos sensores: %d\n", httpResponseCode);
    Serial.println("Resposta: " + http.getString());
  }
  http.end();
}

// Envia o status de funcionamento de cada módulo para a API.
void enviarStatusCompleto() {
  if (!wifiConectado) return;

  HTTPClient http;
  http.begin(statusApiURL);
  http.addHeader("Content-Type", "application/json");

  DynamicJsonDocument doc(1024);
  doc["nome_dispositivo"] = obterNomeExibicao();
  doc["conectado"] = true;
  doc["visor"] = moduloStatus.visor;
  doc["sensor_co2"] = moduloStatus.sensorCO2;
  doc["sensor_temp_umid"] = moduloStatus.sensorTempUmid;
  doc["pluviometro"] = moduloStatus.pluviometro;
  doc["higrometro"] = moduloStatus.higrometro;
  doc["sensor_chuva"] = moduloStatus.sensorChuva;

  String jsonString;
  serializeJson(doc, jsonString);

  Serial.println("Atualizando status na base de dados:");
  Serial.println(jsonString);
  
  int httpResponseCode = http.PUT(jsonString); // PUT é usado para atualizar um recurso existente.

  if (httpResponseCode == 200) { // 200 OK é a resposta esperada para um PUT bem-sucedido.
    Serial.println("✓ Status atualizado na base de dados!");
  } else {
    Serial.printf("✗ Erro ao atualizar status: %d\n", httpResponseCode);
    Serial.println("Resposta: " + http.getString());
  }
  http.end();
}

// --- FUNÇÕES DE EXIBIÇÃO NO DISPLAY ---

// Função principal que gerencia qual tela será exibida.
void atualizarDisplay() {
  // Antes de tentar usar o display, verifica se ele ainda está conectado.
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() != 0) {
    if(moduloStatus.visor){ // Se o display acabou de se desconectar.
        moduloStatus.visor = false;
        mostrarStatusSerial(); // Mostra um resumo no Serial.
        Serial.println("Display desconectado - usando Serial");
    }
    return;
  }
  moduloStatus.visor = true;

  display.clearDisplay(); // Limpa o conteúdo anterior.
  display.setTextSize(1);
  display.setTextColor(WHITE);

  // Estrutura 'switch' para escolher a função de exibição correta.
  switch (telaAtual) {
    case 0: mostrarTelaLogo(); break;
    case 1: mostrarTelaTemperatura(); break;
    case 2: mostrarTelaUmidade(); break;
    case 3: mostrarTelaCO2(); break;
    case 4: mostrarTelaPluviometro(); break;
    case 5: mostrarTelaHigrometro(); break;
    case 6: mostrarTelaSensorChuva(); break;
    case 7: mostrarTelaWiFi(); break;
    case 8: mostrarTelaHorario(); break;
    case 9: mostrarTelaStatusGeral(); break;
  }

  display.display(); // Envia o conteúdo do buffer para a tela.

  // Avança para a próxima tela, voltando para a primeira no final.
  telaAtual = (telaAtual + 1) % totalTelas;
}

// --- Funções para cada tela individual ---

void mostrarTelaLogo() {
  // Mostra o nome do dispositivo e seu endereço MAC.
  display.setTextSize(2);
  display.setCursor(5, 5);
  display.println(obterNomeExibicao());
  display.setTextSize(1);
  display.setCursor(0, 35);
  display.print("Dispositivo: ");
  display.setCursor(0, 45);
  display.print(WiFi.macAddress().substring(9));
  display.setCursor(0, 55);
  display.print("Tela 1/10");
}

void mostrarTelaTemperatura() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== TEMPERATURA ===");
  display.setTextSize(2);
  display.setCursor(0, 20);
  if (moduloStatus.sensorTempUmid) {
    display.printf("%.1f C", temperatura);
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.sensorTempUmid ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 2/10");
}

void mostrarTelaUmidade() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== UMIDADE AR ===");
  display.setTextSize(2);
  display.setCursor(0, 20);
  if (moduloStatus.sensorTempUmid) {
    display.printf("%.1f %%", umidade);
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.sensorTempUmid ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 3/10");
}

void mostrarTelaCO2() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== QUALIDADE DO AR ==="); // Nome mais genérico e correto
  display.setTextSize(2);
  display.setCursor(0, 20);
  if (moduloStatus.sensorCO2) {
    display.printf("%d", qualidadeAr);
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.sensorCO2 ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 4/10");
}

void mostrarTelaPluviometro() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== PLUVIOMETRO ===");
  display.setTextSize(2);
  display.setCursor(0, 20);
  if (moduloStatus.pluviometro) {
    display.printf("%d mm", pluviometro);
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.pluviometro ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 5/10");
}

void mostrarTelaHigrometro() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== UMIDADE DO SOLO ===");
  display.setTextSize(2);
  display.setCursor(0, 25);
  if (moduloStatus.higrometro) {
    // A função map converte a leitura analógica (0-4095) para uma porcentagem (0-100).
    display.printf("%d %%", map(higrometro, 0, 4095, 100, 0)); // Invertido: mais seco = valor maior
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.higrometro ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 6/10");
}

void mostrarTelaSensorChuva() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== SENSOR CHUVA ===");
  display.setTextSize(2);
  display.setCursor(0, 25);
  if (moduloStatus.sensorChuva) {
    display.printf("%s", sensorChuva ? "CHUVA" : "SECO");
  } else {
    display.println("ERRO");
  }
  display.setTextSize(1);
  display.setCursor(0, 45);
  display.printf("Status: %s", moduloStatus.sensorChuva ? "CONECTADO" : "DESCONECTADO");
  display.setCursor(0, 55);
  display.print("Tela 7/10");
}

void mostrarTelaWiFi() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== CONECTIVIDADE ===");
  display.setCursor(0, 15);
  display.printf("WiFi: %s", wifiConectado ? "CONECTADO" : "DESCONECTADO");

  if (wifiConectado) {
    display.setCursor(0, 25);
    display.printf("SSID: %s", WiFi.SSID().c_str());
    display.setCursor(0, 35);
    display.printf("IP: %s", WiFi.localIP().toString().c_str());
    display.setCursor(0, 45);
    display.printf("Sinal: %d dBm", WiFi.RSSI());
  } else {
    display.setCursor(0, 25);
    display.printf("AP: %s", obterNomeAP().c_str());
    display.setCursor(0, 35);
    display.println("Senha: 12345678");
    display.setCursor(0, 45);
    display.println("IP: 192.168.4.1");
  }
  display.setCursor(0, 55);
  display.print("Tela 8/10");
}

void mostrarTelaHorario() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== DATA E HORA ===");

  if (horarioSincronizado) {
    display.setTextSize(2);
    display.setCursor(5, 20);
    display.print(horaAtual);
    display.setTextSize(1);
    display.setCursor(15, 40);
    display.print(dataAtual);
    display.setCursor(0, 50);
    display.print("NTP: Sincronizado");
  } else {
    display.setTextSize(2);
    display.setCursor(20, 20);
    display.print("--:--");
    display.setTextSize(1);
    display.setCursor(15, 40);
    display.print("--/--/----");
    display.setCursor(0, 50);
    display.print("NTP: Sem WiFi");
  }
  display.setCursor(0, 55);
  display.print("Tela 9/10");
}

void mostrarTelaStatusGeral() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("=== STATUS GERAL ===");
  display.setCursor(0, 12);
  display.printf("Visor:    %s", moduloStatus.visor ? "OK" : "ERR");
  display.setCursor(0, 22);
  display.printf("Temp/Umid: %s", moduloStatus.sensorTempUmid ? "OK" : "ERR");
  display.setCursor(0, 32);
  display.printf("CO2:      %s", moduloStatus.sensorCO2 ? "OK" : "ERR");
  display.setCursor(0, 42);
  display.printf("Pluvio:   %s", moduloStatus.pluviometro ? "OK" : "ERR");
  display.setCursor(64, 12);
  display.printf("Higro: %s", moduloStatus.higrometro ? "OK" : "ERR");
  display.setCursor(64, 22);
  display.printf("Chuva: %s", moduloStatus.sensorChuva ? "OK" : "ERR");
  display.setCursor(0, 52);
  display.print("Bot 10s = Reset WiFi");
  display.setCursor(0, 55);
  display.print("Tela 10/10");
}

// Mostra um resumo completo do estado do sistema no Serial Monitor.
// Útil para quando o display não está funcionando.
void mostrarStatusSerial() {
  Serial.println("=== STATUS SISTEMA (Display OFF) ===");
  Serial.printf("Dispositivo: %s\n", obterNomeExibicao().c_str());
  Serial.printf("Data/Hora: %s %s\n", dataAtual.c_str(), horaAtual.c_str());
  Serial.printf("Temperatura: %.1f°C\n", temperatura);
  // ... (restante da função)
}

// Exibe uma mensagem de status temporária no display e no Serial.
void mostrarStatus(String mensagem, int duracao) {
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() == 0) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 25);
    display.println(mensagem);
    display.display();
  }
  Serial.println(mensagem);
  delay(duracao); // Usa um delay aqui, pois é uma função para momentos específicos (setup, reset).
}