<?php
header("Content-Type: application/json");
header('Access-Control-Allow-Origin: *');
header('Access-Control-Allow-Methods: GET, POST, PUT, OPTIONS');
header('Access-Control-Allow-Headers: Content-Type');

if ($_SERVER['REQUEST_METHOD'] == 'OPTIONS') {
    http_response_code(200);
    exit();
}


$uri = array_filter(explode("/", trim(parse_url($_SERVER['REQUEST_URI'], PHP_URL_PATH), "/")));
$uri = array_values($uri);


error_log("REQUEST_URI: " . $_SERVER['REQUEST_URI']);
error_log("URI array: " . print_r($uri, true));


$resource = null;


$recursos_validos = ["sensores", "status_modulo", "status"];

foreach ($uri as $part) {
    if (in_array($part, $recursos_validos)) {
        $resource = $part;
        break;
    }
}

if (!$resource && !empty($uri)) {
    $last_element = end($uri);
    if (in_array($last_element, $recursos_validos)) {
        $resource = $last_element;
    }
}

error_log("Recurso detectado: " . ($resource ?? "null"));

switch ($resource) {
    case "sensores":
        require "api.php"; 
        break;

    case "status_modulo":
    case "status":
        require "status_modulo.php";
        break;

    default:
        http_response_code(404);
        echo json_encode([
            "erro" => "Rota não encontrada",
            "rotas_disponiveis" => [
                "/sensores" => "Gerenciar dados dos sensores (temperatura, umidade, gas)",
                "/status_modulo" => "Gerenciar status dos módulos ESP32 e componentes",
                "/status" => "Alias para /status_modulo"
            ],
            "debug" => [
                "uri_completa" => $_SERVER['REQUEST_URI'],
                "uri_array" => $uri,
                "recurso_buscado" => $resource,
                "metodo" => $_SERVER['REQUEST_METHOD']
            ]
        ]);
}
