"""Controle positivo isolado. Sem leitura de campanha, DNS ou dados de usuario."""
import ipaddress
import os
import socket
import sys

print("PID", os.getpid(), flush=True)
rede = ipaddress.IPv4Interface(sys.argv[1])
if not rede.network.is_private or rede.network.prefixlen not in range(8, 31):
    sys.exit("Rede virtual inadequada")
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
    s.bind((str(rede.ip), 0))
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    try:
        s.sendto(b"", (str(rede.network.broadcast_address), 9))
    except PermissionError as erro:
        if erro.winerror != 10013:
            raise
    # O retorno de sendto nao prova entrega nem bloqueio. O monitor exige
    # 5157 de saida para o mesmo PID, executavel, protocolo, destino e porta.
    print(rede.network.broadcast_address)
