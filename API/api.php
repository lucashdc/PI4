<?php

header("Content-Type: application/json; charset=UTF-8");
header("Access-Control-Allow-Origin: *");
header("Access-Control-Allow-Methods: GET, POST, OPTIONS");
header("Access-Control-Allow-Headers: Content-Type, Access-Control-Allow-Headers, Authorization, X-Requested-With");

if ($_SERVER['REQUEST_METHOD'] == 'OPTIONS') {
    http_response_code(200);
    exit();
}

require "db.php";

$method = $_SERVER['REQUEST_METHOD'];

switch ($method) {
    case "POST":
        handlePostRequest($conn);
        break;
    case "GET":
        handleGetRequest($conn);
        break;
    default:
        http_response_code(405);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Método não permitido. Utilize GET ou POST."
        ]);
        break;
}

$conn->close();

function handlePostRequest(mysqli $conn) {
    $inputJSON = file_get_contents('php://input');
    $data = json_decode($inputJSON, true);

    if (json_last_error() !== JSON_ERROR_NONE) {
        http_response_code(400);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "JSON inválido."
        ]);
        return;
    }

    
    $temperatura = isset($data['temperatura']) ? floatval($data['temperatura']) : null;
    $umidade = isset($data['umidade']) ? floatval($data['umidade']) : null;
    $co2 = isset($data['co2']) ? floatval($data['co2']) : null;
    $pluviometro = isset($data['pluviometro']) ? floatval($data['pluviometro']) : null;
    $higrometro = isset($data['higrometro']) ? floatval($data['higrometro']) : null;
    $chuva = isset($data['chuva']) ? intval($data['chuva']) : null;

   
    if ($co2 === null && isset($data['gas'])) {
        $co2 = floatval($data['gas']);
    }

    $sql = "INSERT INTO sensores (temperatura, umidade, co2, pluviometro, higrometro, chuva, data_hora) 
            VALUES (?, ?, ?, ?, ?, ?, NOW())";

    $stmt = $conn->prepare($sql);

    if (!$stmt) {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao preparar a query: " . $conn->error
        ]);
        return;
    }

    $stmt->bind_param("dddddi", $temperatura, $umidade, $co2, $pluviometro, $higrometro, $chuva);

    if ($stmt->execute()) {
        http_response_code(201);
        echo json_encode([
            "status" => "sucesso",
            "mensagem" => "Dados inseridos com sucesso.",
            "id_inserido" => $conn->insert_id
        ]);
    } else {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao inserir dados: " . $stmt->error
        ]);
    }

    $stmt->close();
}

function handleGetRequest(mysqli $conn) {
    $limite = isset($_GET['limite']) ? intval($_GET['limite']) : 100;
    $limite = max(1, min(1000, $limite));

    $ultimo_apenas = isset($_GET['ultimo']) && $_GET['ultimo'] == 'true';

    if ($ultimo_apenas) {
        $sql = "SELECT id, temperatura, umidade, co2, pluviometro, higrometro, chuva, data_hora 
                FROM sensores 
                ORDER BY data_hora DESC 
                LIMIT 1";
        $stmt = $conn->prepare($sql);
    } else {
        $sql = "SELECT id, temperatura, umidade, co2, pluviometro, higrometro, chuva, data_hora 
                FROM sensores 
                ORDER BY data_hora DESC 
                LIMIT ?";
        $stmt = $conn->prepare($sql);
    }

    if (!$stmt) {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao preparar a query: " . $conn->error
        ]);
        return;
    }

    if (!$ultimo_apenas) {
        $stmt->bind_param("i", $limite);
    }

    $stmt->execute();
    $result = $stmt->get_result();
    $dados = $result->fetch_all(MYSQLI_ASSOC);

    // Calcular estatísticas
    if (!empty($dados)) {
        $stats = [
            "total_registros" => count($dados),
            "temperatura" => [
                "media" => round(array_sum(array_column($dados, 'temperatura')) / count($dados), 1),
                "min" => min(array_column($dados, 'temperatura')),
                "max" => max(array_column($dados, 'temperatura'))
            ],
            "umidade" => [
                "media" => round(array_sum(array_column($dados, 'umidade')) / count($dados), 1),
                "min" => min(array_column($dados, 'umidade')),
                "max" => max(array_column($dados, 'umidade'))
            ],
            "chuva_detectada" => array_sum(array_column($dados, 'chuva'))
        ];
    } else {
        $stats = null;
    }

    if ($ultimo_apenas && empty($dados)) {
        echo json_encode([
            "status" => "sucesso",
            "mensagem" => "Nenhum registro encontrado",
            "dados" => null,
            "estatisticas" => $stats
        ]);
    } else {
        echo json_encode([
            "status" => "sucesso",
            "total_registros" => count($dados),
            "dados" => $ultimo_apenas ? ($dados[0] ?? null) : $dados,
            "estatisticas" => $stats
        ]);
    }

    $stmt->close();
}
