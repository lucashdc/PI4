<?php

header("Content-Type: application/json; charset=UTF-8");
header("Access-Control-Allow-Origin: *");
header("Access-Control-Allow-Methods: GET, POST, PUT, OPTIONS");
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
    case "PUT":
        handlePutRequest($conn);
        break;
    default:
        http_response_code(405);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Método não permitido. Utilize GET, POST ou PUT."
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


    $conectado = isset($data['conectado']) ? boolval($data['conectado']) : true;
    $visor = isset($data['visor']) ? boolval($data['visor']) : false;
    $mq135 = isset($data['mq135']) ? boolval($data['mq135']) : false;
    $dht11 = isset($data['dht11']) ? boolval($data['dht11']) : false;
    $fd10 = isset($data['fd10']) ? boolval($data['fd10']) : false;
    $hl69 = isset($data['hl69']) ? boolval($data['hl69']) : false;
    $hr43 = isset($data['hr43']) ? boolval($data['hr43']) : false;

    $sql = "INSERT INTO status_modulo (conectado, dataHora_conexao, visor, mq135, dht11, fd10, hl69, hr43) 
            VALUES (?, NOW(), ?, ?, ?, ?, ?, ?)";

    $stmt = $conn->prepare($sql);

    if (!$stmt) {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao preparar a query: " . $conn->error
        ]);
        return;
    }

    $stmt->bind_param("iiiiiii", $conectado, $visor, $mq135, $dht11, $fd10, $hl69, $hr43);

    if ($stmt->execute()) {
        http_response_code(201);
        echo json_encode([
            "status" => "sucesso",
            "mensagem" => "Status do módulo inserido com sucesso.",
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

        $sql = "SELECT id, conectado, dataHora_conexao, visor, mq135, dht11, fd10, hl69, hr43 
                FROM status_modulo 
                ORDER BY dataHora_conexao DESC 
                LIMIT 1";
        $stmt = $conn->prepare($sql);
    } else {

        $sql = "SELECT id, conectado, dataHora_conexao, visor, mq135, dht11, fd10, hl69, hr43 
                FROM status_modulo 
                ORDER BY dataHora_conexao DESC 
                LIMIT ?";
        $stmt = $conn->prepare($sql);
        $stmt->bind_param("i", $limite);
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


    foreach ($dados as &$registro) {
        $registro['conectado'] = (bool)$registro['conectado'];
        $registro['visor'] = (bool)$registro['visor'];
        $registro['mq135'] = (bool)$registro['mq135'];
        $registro['dht11'] = (bool)$registro['dht11'];
        $registro['fd10'] = (bool)$registro['fd10'];
        $registro['hl69'] = (bool)$registro['hl69'];
        $registro['hr43'] = (bool)$registro['hr43'];
    }

    if ($ultimo_apenas && empty($dados)) {
        echo json_encode([
            "status" => "sucesso",
            "mensagem" => "Nenhum registro encontrado",
            "dados" => null
        ]);
    } else {
        echo json_encode([
            "status" => "sucesso",
            "total_registros" => count($dados),
            "dados" => $ultimo_apenas ? ($dados[0] ?? null) : $dados
        ]);
    }

    $stmt->close();
}

function handlePutRequest(mysqli $conn) {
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


    if (isset($data['heartbeat']) && $data['heartbeat'] === true) {
        $sql = "UPDATE status_modulo SET conectado = 1, dataHora_conexao = NOW() 
                WHERE id = (SELECT id FROM (SELECT MAX(id) as id FROM status_modulo) as temp)";
        $stmt = $conn->prepare($sql);

        if ($stmt && $stmt->execute()) {
            if ($stmt->affected_rows > 0) {
                echo json_encode([
                    "status" => "sucesso",
                    "mensagem" => "Heartbeat atualizado com sucesso."
                ]);
            } else {

                $sql_insert = "INSERT INTO status_modulo (conectado, dataHora_conexao, visor, mq135, dht11, fd10, hl69, hr43) 
                              VALUES (1, NOW(), 0, 0, 0, 0, 0, 0)";
                $stmt_insert = $conn->prepare($sql_insert);
                if ($stmt_insert && $stmt_insert->execute()) {
                    echo json_encode([
                        "status" => "sucesso",
                        "mensagem" => "Primeiro registro de heartbeat criado."
                    ]);
                } else {
                    http_response_code(500);
                    echo json_encode([
                        "status" => "erro",
                        "mensagem" => "Erro ao criar registro de heartbeat."
                    ]);
                }
                $stmt_insert->close();
            }
        } else {
            http_response_code(500);
            echo json_encode([
                "status" => "erro",
                "mensagem" => "Erro ao atualizar heartbeat."
            ]);
        }
        $stmt->close();
        return;
    }


    $conectado = isset($data['conectado']) ? boolval($data['conectado']) : true;
    $visor = isset($data['visor']) ? boolval($data['visor']) : false;
    $mq135 = isset($data['mq135']) ? boolval($data['mq135']) : false;
    $dht11 = isset($data['dht11']) ? boolval($data['dht11']) : false;
    $fd10 = isset($data['fd10']) ? boolval($data['fd10']) : false;
    $hl69 = isset($data['hl69']) ? boolval($data['hl69']) : false;
    $hr43 = isset($data['hr43']) ? boolval($data['hr43']) : false;


    $sql = "UPDATE status_modulo 
            SET conectado = ?, dataHora_conexao = NOW(), visor = ?, mq135 = ?, dht11 = ?, fd10 = ?, hl69 = ?, hr43 = ?
            WHERE id = (SELECT id FROM (SELECT MAX(id) as id FROM status_modulo) as temp)";

    $stmt = $conn->prepare($sql);

    if (!$stmt) {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao preparar a query: " . $conn->error
        ]);
        return;
    }

    $stmt->bind_param("iiiiiii", $conectado, $visor, $mq135, $dht11, $fd10, $hl69, $hr43);

    if ($stmt->execute()) {
        if ($stmt->affected_rows > 0) {
            echo json_encode([
                "status" => "sucesso",
                "mensagem" => "Status do módulo atualizado com sucesso."
            ]);
        } else {

            handlePostRequest($conn);
            return;
        }
    } else {
        http_response_code(500);
        echo json_encode([
            "status" => "erro",
            "mensagem" => "Erro ao atualizar dados: " . $stmt->error
        ]);
    }

    $stmt->close();
}