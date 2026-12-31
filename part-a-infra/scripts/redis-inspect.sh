#!/usr/bin/env bash
set -euo pipefail

NAMESPACE="${NAMESPACE:-ic7602-p1}"
DEPLOY="deploy/redis"
ACTION="${1:-status}"

run_cli() {
  kubectl exec -n "${NAMESPACE}" "${DEPLOY}" -- redis-cli "$@"
}

case "${ACTION}" in
  status)
    run_cli PING

    run_cli DBSIZE

    run_cli KEYS "app:*"

    run_cli GET rp:cache:algo

    run_cli GET rp:cache:bytes

    run_cli GET rp:cache:clock

    run_cli KEYS "rp:*"
    ;;
  cli)
    kubectl exec -it -n "${NAMESPACE}" "${DEPLOY}" -- redis-cli
    ;;
  flush)
    run_cli FLUSHDB
    ;;
  *)
    exit 1
    ;;
esac