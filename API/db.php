<?php

date_default_timezone_set('America/Sao_Paulo');

$host = "mysql.pratico.app.br";
$user = "pratico11";
$pass = "Pi4Univesp";
$db   = "pratico11";


$conn = new mysqli($host, $user, $pass, $db);


$conn->set_charset("utf8mb4");

if ($conn->connect_error) {

    header('Content-Type: application/json');
    http_response_code(500); // Internal Server Error
    die(json_encode([
        "status" => "erro",
        "mensagem" => "Falha na conexão com o banco de dados: " . $conn->connect_error
    ]));
}
