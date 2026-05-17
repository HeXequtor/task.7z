#include "parser.hpp"

#include <arpa/inet.h>
#include <cstdio>
#include <fstream>
#include <gtest/gtest.h>
#include <unistd.h>

class ParserTest : public ::testing::Test {
protected:
  std::vector<std::string> temp_files_;

  std::string write_temp(const std::string &content) {
    char path[] = "/tmp/port_checker_test_XXXXXX";
    int fd = mkstemp(path);
    [[maybe_unused]] auto n = write(fd, content.c_str(), content.size());
    close(fd);
    temp_files_.push_back(path);
    return path;
  }

  void TearDown() override {
    for (auto &f : temp_files_)
      std::remove(f.c_str());
  }
};

TEST_F(ParserTest, ValidEntries) {
  auto path = write_temp("192.168.1.1:8080\n10.0.0.1:443\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 2u);
  EXPECT_EQ(targets[0].label, "192.168.1.1:8080");
  EXPECT_EQ(ntohs(targets[0].addr.sin_port), 8080);
  EXPECT_EQ(targets[0].addr.sin_family, AF_INET);
  EXPECT_EQ(targets[1].label, "10.0.0.1:443");
  EXPECT_EQ(ntohs(targets[1].addr.sin_port), 443);
}

TEST_F(ParserTest, SkipsEmptyLinesAndComments) {
  auto path = write_temp("\n  \n# comment\n127.0.0.1:22\n\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 1u);
  EXPECT_EQ(targets[0].label, "127.0.0.1:22");
}

TEST_F(ParserTest, HandlesWhitespace) {
  auto path = write_temp("  192.168.1.1:80  \n\t10.0.0.1:443\t\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 2u);
  EXPECT_EQ(targets[0].label, "192.168.1.1:80");
  EXPECT_EQ(targets[1].label, "10.0.0.1:443");
}

TEST_F(ParserTest, EmptyFile) {
  auto path = write_temp("");
  auto targets = parse_targets(path);
  EXPECT_TRUE(targets.empty());
}

TEST_F(ParserTest, FileNotFound) {
  EXPECT_THROW(parse_targets("/nonexistent/path/file.txt"), std::runtime_error);
}

TEST_F(ParserTest, InvalidIP) {
  auto path = write_temp("999.999.999.999:80\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, InvalidPortNonNumeric) {
  auto path = write_temp("127.0.0.1:abc\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, PortZero) {
  auto path = write_temp("127.0.0.1:0\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, PortTooLarge) {
  auto path = write_temp("127.0.0.1:65536\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, NegativePort) {
  auto path = write_temp("127.0.0.1:-1\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, MissingPort) {
  auto path = write_temp("127.0.0.1:\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, MissingIP) {
  auto path = write_temp(":8080\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, NoColon) {
  auto path = write_temp("127.0.0.1 8080\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, TrailingCharsInPort) {
  auto path = write_temp("127.0.0.1:80abc\n");
  EXPECT_THROW(parse_targets(path), std::runtime_error);
}

TEST_F(ParserTest, BoundaryPorts) {
  auto path = write_temp("127.0.0.1:1\n127.0.0.1:65535\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 2u);
  EXPECT_EQ(ntohs(targets[0].addr.sin_port), 1);
  EXPECT_EQ(ntohs(targets[1].addr.sin_port), 65535);
}

TEST_F(ParserTest, CorrectIPAddress) {
  auto path = write_temp("10.20.30.40:8080\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 1u);
  char buf[INET_ADDRSTRLEN];
  inet_ntop(AF_INET, &targets[0].addr.sin_addr, buf, sizeof(buf));
  EXPECT_STREQ(buf, "10.20.30.40");
}

TEST_F(ParserTest, OnlyCommentsAndBlanks) {
  auto path = write_temp("# comment 1\n\n  \n# comment 2\n  \t  \n");
  auto targets = parse_targets(path);
  EXPECT_TRUE(targets.empty());
}

TEST_F(ParserTest, ManyEntries) {
  std::string content;
  for (int i = 1; i <= 100; i++)
    content += "10.0.0." + std::to_string(i % 256) + ":" +
               std::to_string(1000 + i) + "\n";

  auto path = write_temp(content);
  auto targets = parse_targets(path);
  EXPECT_EQ(targets.size(), 100u);
}

TEST_F(ParserTest, WindowsLineEndings) {
  auto path = write_temp("127.0.0.1:80\r\n10.0.0.1:443\r\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 2u);
  EXPECT_EQ(targets[0].label, "127.0.0.1:80");
  EXPECT_EQ(targets[1].label, "10.0.0.1:443");
}

TEST_F(ParserTest, LeadingZerosInPort) {
  auto path = write_temp("127.0.0.1:0080\n");
  auto targets = parse_targets(path);

  ASSERT_EQ(targets.size(), 1u);
  EXPECT_EQ(ntohs(targets[0].addr.sin_port), 80);
}
