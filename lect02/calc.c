#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[]) {
	if(argc != 4) {
	    printf("Usage: %s num1 operator num2\n", argv[0]);
	    return 1;
}

double a = atof(argv[1]);
double b = atof(argv[3]);
char op = argv[2][0];
double res;

if(op == '+') res = a + b;
else if(op == '-') res = a - b;
else if(op == '*') res = a * b;
else if(op == '/') {
	if(b == 0) {printf("Error: divide by zero\n"); return 1; }
	res = a / b;
} else {
	printf("Invalid operator\n");
	return 1;
}
printf("Result: %f\n", res);
return 0;
}
