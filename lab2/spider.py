import yaml
import os
import sys
import time
import json
import hashlib
import logging
from urllib.parse import urlparse, quote
from typing import Dict, List, Optional
import pymongo
from pymongo import MongoClient
import requests
from requests.adapters import HTTPAdapter
from urllib3.util.retry import Retry


class CorpusSpider:
    """Поисковый робот для обкачки документов корпуса
    (ru.stackoverflow.com и русская Википедия)"""

    def __init__(self, settings_path: str):
        """
        Инициализация краулера

        Args:
            settings_path: путь к YAML конфигурационному файлу
        """

        self.settings = self.read_settings(settings_path)


        self.init_logging()


        self.db = self.open_mongodb()
        self.collection = self.db[self.settings['db']['collection']]


        self.ensure_indexes()


        self.session = self.build_session()


        self.counters = {
            'total_crawled': 0,
            'new_documents': 0,
            'updated_documents': 0,
            'skipped_documents': 0,
            'failed_documents': 0,
            'start_time': time.time(),
            'last_checkpoint': None
        }


        self.running = True
        self.resume_url = None

        self.logger.info("Поисковый робот инициализирован")
        self.logger.info(f"Источники: {list(self.settings['sources'].keys())}")

    def read_settings(self, settings_path: str) -> Dict:
        """Загрузка YAML конфигурации"""
        try:
            with open(settings_path, 'r', encoding='utf-8') as f:
                config = yaml.safe_load(f)


            required_sections = ['db', 'logic', 'sources']
            for section in required_sections:
                if section not in config:
                    raise ValueError(f"Отсутствует обязательная секция: {section}")

            return config

        except FileNotFoundError:
            print(f"Ошибка: Конфигурационный файл не найден: {settings_path}")
            sys.exit(1)
        except yaml.YAMLError as e:
            print(f"Ошибка парсинга YAML: {e}")
            sys.exit(1)
        except Exception as e:
            print(f"Ошибка загрузки конфигурации: {e}")
            sys.exit(1)

    def init_logging(self):
        """Настройка логирования"""
        log_opts = self.settings.get('logging', {})


        self.logger = logging.getLogger('CorpusSpider')
        self.logger.setLevel(getattr(logging, log_opts.get('level', 'INFO')))


        formatter = logging.Formatter(
            '%(asctime)s - %(name)s - %(levelname)s - %(message)s'
        )


        console_handler = logging.StreamHandler(sys.stderr)
        console_handler.setFormatter(formatter)
        self.logger.addHandler(console_handler)


        log_file = log_opts.get('file', 'spider.log')
        if log_file:
            file_handler = logging.FileHandler(log_file, encoding='utf-8')
            file_handler.setFormatter(formatter)
            self.logger.addHandler(file_handler)

    def open_mongodb(self) -> MongoClient:
        """Подключение к MongoDB"""
        db_opts = self.settings['db']

        try:

            connection_string = f"mongodb://{db_opts['host']}:{db_opts['port']}"


            client = MongoClient(
                connection_string,
                serverSelectionTimeoutMS=5000
            )


            client.server_info()


            self.logger.info(f"Успешное подключение к MongoDB: {db_opts['database']}")
            return client[db_opts['database']]

        except Exception as e:
            self.logger.error(f"Ошибка подключения к MongoDB: {e}")
            sys.exit(1)

    def ensure_indexes(self):
        """Создание индексов для оптимальной работы"""
        try:

            self.collection.create_index([("url", pymongo.ASCENDING)], unique=True)


            self.collection.create_index([
                ("source", pymongo.ASCENDING),
                ("crawl_timestamp", pymongo.DESCENDING)
            ])


            self.collection.create_index([("content_hash", pymongo.ASCENDING)])

            self.logger.info("Индексы созданы успешно")

        except Exception as e:
            self.logger.warning(f"Ошибка создания индексов: {e}")

    def build_session(self) -> requests.Session:
        """Создание сессии requests с ретраями"""
        session = requests.Session()


        session.headers.update({
            'User-Agent': self.settings['robots_txt'].get('user_agent', 'CorpusCrawlerBot/1.0'),
            'Accept': 'text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8',
            'Accept-Language': 'ru-RU,ru;q=0.9,en;q=0.8',
            'Accept-Encoding': 'gzip, deflate',
            'Connection': 'keep-alive'
        })


        retry_policy = Retry(
            total=self.settings['logic'].get('retry_attempts', 3),
            backoff_factor=1,
            status_forcelist=[429, 500, 502, 503, 504],
            allowed_methods=["GET", "HEAD"]
        )

        adapter = HTTPAdapter(max_retries=retry_policy)
        session.mount("http://", adapter)
        session.mount("https://", adapter)

        return session

    def canonize_url(self, url: str) -> str:
        """
        Нормализация URL: scheme + host + path (+ query).

        Путь приводится к percent-encoding --- URL статей Википедии
        содержат кириллицу, и один и тот же документ должен попадать
        в базу по одному каноническому URL.

        Args:
            url: исходный URL

        Returns:
            нормализованный URL
        """
        try:
            parsed = urlparse(url)

            path = quote(parsed.path, safe="/:%")
            normalized = f"{parsed.scheme}://{parsed.netloc}{path}"
            if parsed.query:
                normalized += f"?{parsed.query}"

            return normalized

        except Exception as e:
            self.logger.warning(f"Ошибка нормализации URL {url}: {e}")
            return url

    def compute_digest(self, content: str) -> str:
        """Вычисление хэша контента для определения изменений"""
        return hashlib.md5(content.encode('utf-8')).hexdigest()

    def needs_recrawl(self, doc_item: Dict) -> bool:
        """
        Проверка, нужно ли переобкачивать документ

        Args:
            doc_item: документ из базы данных

        Returns:
            True если нужно переобкачать
        """
        if not doc_item:
            return True


        last_crawl = doc_item.get('crawl_timestamp', 0)


        days_passed = (time.time() - last_crawl) / (24 * 3600)


        refresh_days = self.settings['logic'].get('refresh_interval_days', 7)

        return days_passed > refresh_days

    def store_checkpoint(self, url: str):
        """Сохранение контрольной точки (последний обработанный URL)"""
        try:
            checkpoints_coll = self.db['crawler_checkpoints']

            checkpoint_payload = {
                'crawler_id': 'corpus_crawler',
                'resume_url': url,
                'timestamp': time.time(),
                'stats': self.counters
            }

            checkpoints_coll.update_one(
                {'crawler_id': 'corpus_crawler'},
                {'$set': checkpoint_payload},
                upsert=True
            )

            self.resume_url = url
            self.logger.debug(f"Контрольная точка сохранена: {url}")

        except Exception as e:
            self.logger.error(f"Ошибка сохранения контрольной точки: {e}")

    def restore_checkpoint(self) -> Optional[str]:
        """Загрузка последней контрольной точки"""
        try:
            checkpoints_coll = self.db['crawler_checkpoints']

            checkpoint = checkpoints_coll.find_one(
                {'crawler_id': 'corpus_crawler'}
            )

            if checkpoint:
                self.resume_url = checkpoint.get('resume_url')
                self.logger.info(f"Загружена контрольная точка: {self.resume_url}")
                return self.resume_url

            return None

        except Exception as e:
            self.logger.error(f"Ошибка загрузки контрольной точки: {e}")
            return None

    def fetch_url(self, url: str, source_name: str, honor_robots_txt: bool = True) -> Optional[Dict]:
        """
        Обкачка одного URL

        Args:
            url: URL для обкачки
            source_name: имя источника
            honor_robots_txt: проверять ли robots.txt

        Returns:
            словарь с данными документа или None при ошибке
        """
        try:

            canonical_url = self.canonize_url(url)

            self.logger.info(f"Обкачка: {canonical_url}")

            if honor_robots_txt:
                if not self.allowed_by_robots(url, source_name):
                    self.logger.warning(f"URL заблокирован robots.txt: {url}")
                    return None


            response = self.session.get(
                url,
                timeout=self.settings['logic'].get('timeout_seconds', 30)
            )

            response.raise_for_status()


            content = response.text

            content_type = response.headers.get('Content-Type', '')
            if 'text/html' not in content_type and 'xhtml' not in content_type:
                self.logger.warning(f"Неподдерживаемый контент ({content_type}): {url}")
                return None


            content_hash = self.compute_digest(content)


            title = self.pull_title(content, source_name)


            doc_item = {
                'url': canonical_url,
                'original_url': url,
                'html_content': content,
                'content_hash': content_hash,
                'title': title,
                'source': source_name,
                'crawl_timestamp': int(time.time()),
                'response_code': response.status_code,
                'content_length': len(content),
                'content_type': response.headers.get('Content-Type', ''),
                'last_modified': response.headers.get('Last-Modified', '')
            }

            return doc_item

        except requests.exceptions.Timeout:
            self.logger.error(f"Таймаут при обкачке: {url}")
            self.counters['failed_documents'] += 1
            return None
        except requests.exceptions.HTTPError as e:
            self.logger.error(f"HTTP ошибка {e.response.status_code}: {url}")
            self.counters['failed_documents'] += 1
            return None
        except Exception as e:
            self.logger.error(f"Ошибка обкачки {url}: {e}")
            self.counters['failed_documents'] += 1
            return None

    def allowed_by_robots(self, url: str, source_name: str) -> bool:
        """Проверка robots.txt"""
        try:
            parsed = urlparse(url)
            robots_url = f"{parsed.scheme}://{parsed.netloc}/robots.txt"

            response = self.session.get(robots_url, timeout=5)

            if response.status_code == 200:

                user_agent = self.settings['robots_txt'].get('user_agent', 'CorpusCrawlerBot')
                robots_content = response.text


                lines = robots_content.split('\n')
                in_our_block = False

                for line in lines:
                    line = line.strip()

                    if line.lower().startswith('user-agent:'):
                        agent = line[11:].strip()
                        in_our_block = (agent == '*' or user_agent in agent)

                    elif in_our_block and line.lower().startswith('disallow:'):
                        path = line[9:].strip()
                        if path == '/' or parsed.path.startswith(path):
                            return False

            return True

        except Exception:

            return True

    def pull_title(self, html_content: str, source_name: str) -> str:
        """Извлечение заголовка из HTML (тег <title>)"""
        try:

            lower = html_content.lower()
            start = lower.find('<title>')
            if start != -1:
                start += 7
                end = lower.find('</title>', start)
                if end != -1:
                    title = html_content[start:end].strip()
                    return title[:200]

            return f"Документ из {source_name}"

        except Exception:
            return f"Документ из {source_name}"

    def collect_source_urls(self, source_name: str, source_opts: Dict) -> List[str]:
        """
        Получение списка URL для обкачки из источника.

        Seed-список --- корпус первой лабораторной работы: из файла
        docs.jsonl берётся URL каждого документа (страница вопроса
        ru.stackoverflow.com или статья ru.wikipedia.org).

        Args:
            source_name: имя источника
            source_opts: конфигурация источника

        Returns:
            список URL для обкачки
        """
        urls = []

        try:

            docs_path = source_opts.get('docs_path', '')

            with open(docs_path, 'r', encoding='utf-8') as f:
                for line in f:
                    line = line.strip()
                    if not line:
                        continue

                    try:
                        doc = json.loads(line)
                    except json.JSONDecodeError:
                        continue

                    url = doc.get('meta', {}).get('url', '')
                    if url:
                        urls.append(url)


            urls = list(dict.fromkeys(urls))

            self.logger.info(f"Собрано {len(urls)} URL из {docs_path}")

        except FileNotFoundError:
            self.logger.error(f"Файл корпуса не найден: {docs_path}")
        except Exception as e:
            self.logger.error(f"Ошибка чтения корпуса {docs_path}: {e}")

        return urls

    def store_document(self, doc_item: Dict) -> bool:
        """
        Обработка и сохранение документа в базу данных

        Args:
            doc_item: документ для сохранения

        Returns:
            True если успешно сохранено
        """
        try:

            stored_doc = self.collection.find_one({'url': doc_item['url']})

            if stored_doc:

                if stored_doc.get('content_hash') == doc_item['content_hash']:

                    self.collection.update_one(
                        {'_id': stored_doc['_id']},
                        {'$set': {'crawl_timestamp': doc_item['crawl_timestamp']}}
                    )
                    self.counters['skipped_documents'] += 1
                    self.logger.debug(f"Документ не изменился: {doc_item['url']}")
                    return True
                else:

                    doc_item['previous_versions'] = stored_doc.get('previous_versions', []) + [{
                        'content_hash': stored_doc.get('content_hash'),
                        'crawl_timestamp': stored_doc.get('crawl_timestamp'),
                        'title': stored_doc.get('title')
                    }]

                    self.collection.update_one(
                        {'_id': stored_doc['_id']},
                        {'$set': doc_item}
                    )
                    self.counters['updated_documents'] += 1
                    self.logger.info(f"Документ обновлен: {doc_item['url']}")
                    return True
            else:

                self.collection.insert_one(doc_item)
                self.counters['new_documents'] += 1
                self.logger.info(f"Новый документ сохранен: {doc_item['url']}")
                return True

        except Exception as e:
            self.logger.error(f"Ошибка сохранения документа: {e}")
            return False

    def start_crawl(self):
        """Основной цикл работы краулера"""
        self.logger.info("Запуск поискового робота...")


        resume_url = self.restore_checkpoint()


        url_queue = []

        for source_name, source_opts in self.settings['sources'].items():
            if source_opts.get('enabled', True):
                self.logger.info(f"Обработка источника: {source_name}")

                urls = self.collect_source_urls(source_name, source_opts)
                max_docs = self.settings['logic'].get('max_documents_per_source', 100)


                urls = urls[:max_docs]


                for url in urls:
                    url_queue.append({
                        'url': url,
                        'source_name': source_opts['source_name'],
                        'honor_robots_txt': source_opts.get(
                            'honor_robots_txt',
                            self.settings['robots_txt'].get('honor_robots_txt', True)
                        )
                    })

        self.logger.info(f"Всего URL для обкачки: {len(url_queue)}")


        resume_pos = 0
        if resume_url:
            for i, url_item in enumerate(url_queue):
                if url_item['url'] == resume_url:
                    resume_pos = i + 1
                    self.logger.info(f"Продолжаем с позиции {resume_pos}")
                    break


        for i in range(resume_pos, len(url_queue)):
            if not self.running:
                self.logger.info("Остановка краулера по запросу")
                break

            url_item = url_queue[i]
            url = url_item['url']
            source_name = url_item['source_name']
            respect_robots = url_item.get('honor_robots_txt', True)


            stored_doc = self.collection.find_one({'url': self.canonize_url(url)})
            if stored_doc and not self.needs_recrawl(stored_doc):
                self.counters['skipped_documents'] += 1
                self.logger.debug(f"Пропускаем (слишком рано для переобкачки): {url}")
                continue


            doc_item = self.fetch_url(url, source_name, respect_robots)

            if doc_item:

                success = self.store_document(doc_item)

                if success:
                    self.counters['total_crawled'] += 1


                    self.store_checkpoint(url)


                    if self.counters['total_crawled'] % 10 == 0:
                        self.log_progress()

            delay = self.settings['logic'].get('delay_between_requests', 2.0)
            time.sleep(delay)


        self.log_progress()
        self.persist_summary()

        self.logger.info("Работа поискового робота завершена")

    def log_progress(self):
        """Вывод текущей статистики"""
        elapsed = time.time() - self.counters['start_time']

        counters_text = f"""
        === СТАТИСТИКА КРАУЛЕРА ===
        Всего обработано: {self.counters['total_crawled']}
        Новых документов: {self.counters['new_documents']}
        Обновленных документов: {self.counters['updated_documents']}
        Пропущенных документов: {self.counters['skipped_documents']}
        Ошибок обкачки: {self.counters['failed_documents']}
        Прошедшее время: {elapsed:.1f} секунд
        Скорость: {self.counters['total_crawled']/max(elapsed, 1):.2f} документов/секунду
        ============================
        """

        self.logger.info(counters_text)

    def persist_summary(self):
        """Сохранение финальной статистики"""
        try:
            summary_coll = self.db['crawler_statistics']

            summary_doc = {
                'timestamp': time.time(),
                'stats': self.counters,
                'config': {
                    'sources': list(self.settings['sources'].keys()),
                    'delay': self.settings['logic'].get('delay_between_requests')
                }
            }

            summary_coll.insert_one(summary_doc)

            self.logger.info("Финальная статистика сохранена")

        except Exception as e:
            self.logger.error(f"Ошибка сохранения статистики: {e}")

    def stop(self):
        """Остановка краулера"""
        self.running = False
        self.logger.info("Получен сигнал остановки")


def on_signal(signum, frame):
    """Обработчик сигналов для graceful shutdown"""
    print("\nПолучен сигнал остановки...")
    if 'spider' in globals():
        spider.stop()


if __name__ == "__main__":
    import signal


    if len(sys.argv) != 2:
        print("Использование: python spider.py <путь_к_settings.yaml>")
        print("Пример: python spider.py settings.yaml")
        sys.exit(1)

    settings_path = sys.argv[1]


    spider = CorpusSpider(settings_path)


    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)

    try:
        spider.start_crawl()
    except KeyboardInterrupt:
        print("\nКраулер остановлен пользователем")
        spider.stop()
    except Exception as e:
        print(f"Критическая ошибка: {e}")
        import traceback
        traceback.print_exc()
