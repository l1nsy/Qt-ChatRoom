TEMPLATE = subdirs

SUBDIRS = server \
          client

# 两个子项目都依赖 common/protocol.pri，彼此没有编译顺序要求
server.file = server/server.pro
client.file = client/client.pro
