import socket
import time
import pika

name = socket.gethostname()

def handle(ch, method, props, body):
    n = int(body)
    time.sleep(2)
    print(f"worker {name}: {n}^2 = {n * n}")
    ch.basic_ack(delivery_tag=method.delivery_tag)

conn = pika.BlockingConnection(pika.ConnectionParameters("rabbit"))
ch = conn.channel()
ch.queue_declare(queue="tasks")
ch.basic_qos(prefetch_count=1)
ch.basic_consume(queue="tasks", on_message_callback=handle)
ch.start_consuming()
