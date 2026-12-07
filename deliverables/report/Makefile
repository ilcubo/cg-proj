.PHONY: all pages preview clean

all: main.pdf

main.pdf: main.tex refs.bib sections/*.tex ../../deliverables/figures/*.pdf
	pdflatex -interaction=nonstopmode -halt-on-error main
	bibtex main
	pdflatex -interaction=nonstopmode -halt-on-error main
	pdflatex -interaction=nonstopmode -halt-on-error main

pages: main.pdf
	pdfinfo main.pdf | grep Pages

preview: main.pdf
	pdftoppm -png -r 60 main.pdf page

clean:
	rm -f *.aux *.bbl *.blg *.fdb_latexmk *.fls *.log *.out *.pdf *.png *.synctex.gz *.toc *.lof *.lot missfont.log
