filename=report

pdf:
	pdflatex ${filename}.tex
	pdflatex ${filename}.tex
	mv report.pdf ../labs_1-8_report.pdf

clean:
	rm -f ${filename}.{pdf,log,aux,out,toc}
